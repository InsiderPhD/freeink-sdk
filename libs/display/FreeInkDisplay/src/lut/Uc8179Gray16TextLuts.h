#pragma once

#include <cstdint>

// 16-level pages on the X4 Pro (UC8179) without a flash: a page turn that puts the darker half of the levels up
// black, then two passes that bring every level to its tone (Uc8179Driver::beginGray16Text / finishGray16Text).
//
// Each table frame gives a pixel one of four rows by its code (DTM1 * 2 + DTM2: 0 BB, 1 BW, 2 WB, 3 WW).
//   Turn    0 hold (paper that stays paper, black that stays black), 1 to black, 2 dark old ink to white,
//           3 light old gray to white.
//   Pass 1  first toward white, then toward black, so a white-base pixel darkens from paper and a black-base one
//           is lifted and set back. Rows end together: pixels that finish at different times pull each other.
//   Pass 2  nudges toward white at a lowered source voltage.
// Levels 0-7 stand on a white base and 8-15 on a black one, so the turn alone reads as an ordinary B/W page.
//
// VCOM matters more than the doses. At the controller's reset value (0)
// pixels creep toward white in every frame that does not drive them: 11 L* on black over six frames. From 0x14 to
// 0x28 the creep is under 0.3 L*. Every frame here therefore writes the panel's own VCOM_DC (the driver's
// _vcomDc), after these registers. The levels were measured at 0x14, the driver's value until a panel has its own
// readings; at 0x1E the middle and dark ones came out 3-5 L* darker.
//
// Measured 2026-12-23 on one X4 Pro (PDI UC8179, LUT_VER 01) at room temperature with CrossPoint's Gray16Lab
// bench: an iPhone on a stand, patches read against black and white in the same frame, all 32 paths averaged over
// three runs and three old pages (paper, black, a mid gray; paper weighted double). The L* scale assumes 70 for
// paper and 20 for black. There is no temperature compensation.
namespace freeink::uc8179_gray16_text {

struct Path {
  bool whiteBase;
  uint8_t pass1;
  uint8_t pass2;
};

// Level 0 (paper) .. 15 (black). Level 0's pass 2 is chosen by the driver: hold on standing paper, row 3 where the
// old page had ink.
inline constexpr Path kPaths[16] = {
    {true, 0, 0},  {true, 1, 3},  {true, 1, 2},  {true, 2, 3},  {true, 2, 2},  {true, 2, 0},
    {true, 3, 2},  {true, 3, 0},  {false, 1, 1}, {false, 2, 2}, {false, 3, 2}, {false, 2, 1},
    {false, 3, 1}, {false, 0, 2}, {false, 0, 1}, {false, 0, 0},
};
inline constexpr uint16_t kBlackBaseLevels = 0xFF00;

// L* in tenths, in the turn.
inline constexpr int16_t kLevelTenths[16] = {700, 672, 654, 630, 584, 555, 510, 471,
                                             444, 419, 390, 369, 341, 317, 283, 224};

// A full-screen picture (Uc8179Driver::displayGray16Image: sleep covers, the picture viewer) starts from a full
// refresh instead of the turn. Same passes, its own choice of the 32 paths and its own tones, because the tones
// depend on how much of the panel is driven at once: from one patch on paper to a full screen, the black-base
// levels come out 7 to 10 L* darker, the white-base ones 1 to 5. A page of text is the first case, a picture the
// second, so these were measured with the whole screen filled with a mix of all levels.
// The bases meet between levels 6 and 7, at the pair that dithers most evenly. The obvious neighbours there
// ({true, 3, 0} and {false, 1, 2}) mix up to 7 L* lighter than their mean, which drew an edge across a soft
// gradient.
// Measured 2026-12-23 on the same panel and scale. The tones are the mean of two sittings some hours apart: the
// second drew the middle and dark levels 3 to 8 L* darker from the same waveforms, the camera ruled out. In the
// second sitting dithered ramps of this set landed within 3 L* of the wanted tone, 1.4 rms, on a page of all tones;
// a mostly light or mostly dark page is up to 5 off.
inline constexpr Path kImagePaths[16] = {
    {true, 0, 0},  {true, 1, 3},  {true, 1, 0},  {true, 2, 3},  {true, 2, 2},  {true, 2, 0},
    {true, 3, 2},  {false, 2, 3}, {false, 3, 3}, {false, 1, 2}, {false, 2, 2}, {false, 1, 0},
    {false, 3, 1}, {false, 2, 0}, {false, 0, 1}, {false, 0, 0},
};
inline constexpr int16_t kImageLevelTenths[16] = {705, 678, 654, 620, 589, 573, 503, 428,
                                                  391, 378, 334, 318, 283, 249, 214, 191};

// A picture inside a page goes out in the turn, with the text's kPaths, but at a picture's load: the text levels'
// tones there, for the picture's dither. Same two sittings; 1.2 rms on dithered ramps, where kLevelTenths was 4.0
// and up to 8 L* too dark.
inline constexpr int16_t kPictureLevelTenths[16] = {705, 673, 657, 613, 577, 564, 489, 458,
                                                    388, 357, 338, 324, 306, 248, 225, 199};

// Records of command, length, bytes. 0x30 = 0x0F: 200 Hz. Pass 2 also lowers VDL to 8.4 V (0x01).
inline constexpr uint8_t kRegisters[] = {0x30, 0x01, 0x0F};
inline constexpr uint8_t kPass2Registers[] = {0x30, 0x01, 0x0F, 0x01, 0x05, 0x07, 0x17, 0x3A, 0x1E, 0x03};

// One row: up to four phases (drive bits 00 none, 01 toward black, 10 toward white, first phase highest) and their
// lengths in frames, once. Expanded to the controller's 42 bytes by the driver.
struct Row {
  uint8_t phases;
  uint8_t frames[4];
};
struct Frame {
  uint8_t total;  // frames; VCOM's row
  Row code[4];
};
inline constexpr Frame kTurn = {40,
                                {{0x00, {40, 0, 0, 0}},
                                 {0x40, {40, 0, 0, 0}},
                                 {0x80, {40, 0, 0, 0}},
                                 {0x60, {14, 26, 0, 0}}}};
inline constexpr Frame kPass1 = {26,
                                 {{0x00, {26, 0, 0, 0}},
                                  {0x24, {11, 9, 6, 0}},
                                  {0x24, {6, 10, 10, 0}},
                                  {0x24, {0, 12, 14, 0}}}};
inline constexpr Frame kPass2 = {6,
                                 {{0x00, {6, 0, 0, 0}},
                                  {0x20, {4, 2, 0, 0}},
                                  {0x20, {3, 3, 0, 0}},
                                  {0x80, {6, 0, 0, 0}}}};

}  // namespace freeink::uc8179_gray16_text
