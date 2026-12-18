// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

namespace VideoLayout {

struct Size {
	int width;
	int height;
};

constexpr Size classic{800, 600};
constexpr Size fullHD{1920, 1080};
constexpr int sidebarWidth = 224;
constexpr int headerHeight = 56;

// The world uses the selected size. Full-screen menu artwork stays at 800x600.
extern Size game;
extern Size screen;

inline bool fullHDEnabled()
{
	return game.width == fullHD.width;
}

inline int sidebarOffset()
{
	return game.width - classic.width;
}

}
