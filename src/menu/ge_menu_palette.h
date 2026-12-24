// The dossier's colours, for everything drawn in its style: the menu and the
// weapon wheel.

#pragma once

#include <imgui.h>

namespace ge::menu {

inline constexpr ImU32 kDim = IM_COL32(8, 7, 6, 158);              // the game behind
inline constexpr ImU32 kFolderTop = IM_COL32(220, 205, 165, 255);  // manila, lit from above
inline constexpr ImU32 kFolderBottom = IM_COL32(212, 196, 152, 255);
inline constexpr ImU32 kFolderEdge = IM_COL32(120, 104, 66, 242);
inline constexpr ImU32 kRailTop = IM_COL32(204, 188, 143, 255);    // the left column, a shade darker
inline constexpr ImU32 kRailBottom = IM_COL32(195, 178, 130, 255);
inline constexpr ImU32 kCrease = IM_COL32(96, 80, 44, 120);        // a fold or hairline pressed into the card
inline constexpr ImU32 kSheen = IM_COL32(255, 255, 255, 92);       // light catching an upper edge
inline constexpr ImU32 kInk = IM_COL32(42, 37, 30, 255);
inline constexpr ImU32 kInkSoft = IM_COL32(91, 79, 56, 255);
inline constexpr ImU32 kRed = IM_COL32(168, 38, 28, 255);
inline constexpr ImU32 kRedEdge = IM_COL32(100, 18, 12, 160);
inline constexpr ImU32 kPaper = IM_COL32(244, 237, 216, 255);      // the selected row, and knobs
inline constexpr ImU32 kPlate = IM_COL32(239, 229, 198, 255);      // the lighter card values sit on
inline constexpr ImU32 kPlateEdge = IM_COL32(42, 37, 30, 199);
inline constexpr ImU32 kRowFill = IM_COL32(228, 217, 188, 255);
inline constexpr ImU32 kRowEdge = IM_COL32(128, 110, 68, 128);
inline constexpr ImU32 kRowShade = IM_COL32(80, 60, 20, 38);       // the line of shadow under a row
inline constexpr ImU32 kLift = IM_COL32(80, 50, 10, 86);           // the shadow under whatever is picked
inline constexpr ImU32 kKnobShade = IM_COL32(35, 25, 5, 105);
inline constexpr ImU32 kTrack = IM_COL32(161, 145, 106, 255);
inline constexpr ImU32 kTrackShade = IM_COL32(40, 30, 10, 60);
inline constexpr ImU32 kSwitchOff = IM_COL32(181, 165, 122, 255);
inline constexpr ImU32 kSwitchEdge = IM_COL32(42, 37, 30, 140);
inline constexpr ImU32 kMarkTrack = IM_COL32(42, 37, 30, 36);      // the scroll mark
inline constexpr ImU32 kMarkThumb = IM_COL32(42, 37, 30, 140);
inline constexpr ImU32 kStamp = IM_COL32(168, 38, 28, 199);
inline constexpr ImU32 kSheet = IM_COL32(216, 201, 160, 235);      // under an open list

}  // namespace ge::menu
