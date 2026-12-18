/*
 * Seven Kingdoms: Ambition
 *
 * Copyright 2025–2026 Tim Sviridov
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

/**
 * @file
 *
 * Header file for Ambition::UserInterface.
 */

#pragma once

#include "COLOR.h"
#include "OFONT.h"
#include "OVGA.h"

#include <vector>

#include "Ambition_coordinates.hh"

class Button3D;
class Font;
class GetA;
class SlideVBar;


namespace Ambition::UserInterface {

enum class BuildingMenu {
  _7kaa,

  AssassinationConfirmation,
  StealReportConfirmation,
};

enum class Clear {
  None,
  TextArea,
  EntireArea,
};

enum class HorizontalAlignment {
  Left,
  Centre,
  Right,
};
enum class VerticalAlignment {
  Top,
  Centre,
  Bottom,
};


extern int rankReportComparison7kaaNationRecordNumber;

extern BuildingMenu buildingMenu;
extern int reportType;
extern short selected7kaaFirmOrTownRecordNumber;


struct Pixel {
  int left;
  int top;

  constexpr bool operator==(const Pixel rhs) const noexcept {
    return left == rhs.left && top == rhs.top;
  }
};

struct Size {
  int width = 0;
  int height = 0;
};

struct Rectangle {
  Pixel start;
  Pixel end;

  constexpr static Rectangle fromPixel(
    const Pixel start,
    const int width,
    const int height
  ) {
    return fromPixel(start, { width, height });
  }
  constexpr static Rectangle fromPixel(
    const Pixel start,
    Size size
  ) {
    return {
      .start = start,
      .end = {
        .left = start.left + size.width - 1,
        .top = start.top + size.height - 1,
      },
    };
  }
  static Rectangle fromWorldRectangle(
    const Coordinates::Rectangle& coordinateRectangle
  );

  inline bool operator==(const Rectangle& rhs) const noexcept {
    return start == rhs.start && end == rhs.end;
  }

  constexpr Size size(
  ) const {
    return {
      .width = width(),
      .height = height(),
    };
  }

  constexpr int width(
  ) const {
    return end.left - start.left + 1;
  }
  constexpr int height(
  ) const {
    return end.top - start.top + 1;
  }

  bool contains(
    const Pixel pixel
  ) const;
  bool contains(
    const Rectangle& rectangle
  ) const;

  struct Space {
    unsigned int left = 0;
    unsigned int right = 0;
    unsigned int top = 0;
    unsigned int bottom = 0;
  };

  Rectangle inner(
    const Space& padding
  ) const;
  Rectangle inner(
    int paddingLeft,
    int paddingTop = -1,
    int paddingRight = -1,
    int paddingBottom = -1
  ) const;

  Rectangle outer(
    const Space& margin
  ) const;
  Rectangle outer(
    const int marginLeft,
    int marginTop = -1,
    int marginRight = -1,
    int marginBottom = -1
  ) const;

  Rectangle internal(
    const Size size,
    const HorizontalAlignment horizontalAlignment = HorizontalAlignment::Left,
    const VerticalAlignment verticalAlignment = VerticalAlignment::Top
  ) const;

  Rectangle intersection(
    const Rectangle with
  ) const;

  bool intersects(
    const Rectangle& with
  ) const;
};

struct Scrollbar;


constexpr Size BUTTON_SIZE = {
  .width = 46,
  .height = 38,
};

constexpr Size BUTTON_SIZE_WITH_SHADOW = {
  .width = BUTTON_SIZE.width + 4,
  .height = BUTTON_SIZE.height + 6,
};

// Fixed-size menu and report artwork uses the classic layout.
constexpr auto BOUNDS = Rectangle::fromPixel(
  {
    .left = 0,
    .top = 0,
  },
  {
    .width = VideoLayout::classic.width,
    .height = VideoLayout::classic.height,
  }
);

inline Rectangle bufferBounds(VgaBuf& buffer) {
  return Rectangle::fromPixel({ 0, 0 }, buffer.buf_width(), buffer.buf_height());
}

inline Rectangle worldViewport() {
  return Rectangle::fromPixel(
    { 0, VideoLayout::headerHeight },
    VideoLayout::game.width - VideoLayout::sidebarWidth,
    VideoLayout::game.height - VideoLayout::headerHeight
  );
}

const auto VIEWPORT = BOUNDS.internal(
  {
    .width = 576,
    .height = 544,
  },
  HorizontalAlignment::Left,
  VerticalAlignment::Bottom
);

constexpr auto TEXT_BOX_PADDING = 13;

extern const Size SCROLL_BUTTON_SIZE;

namespace Singleplayer {

namespace GameSetup {

extern const Rectangle POLITY_COUNT_BUTTON;
extern const Rectangle RANDOM_CIVILISATION_BUTTON;

} // namespace Singleplayer::GameSetup

} // namespace Singleplayer

namespace Multiplayer {

namespace GameSetup {

namespace Chat {

extern Font& FONT;

extern const Rectangle AREA;
extern const Rectangle DRAFT_AREA;
extern const Rectangle DRAFT_TEXT_AREA;
extern const Rectangle HISTORY_AREA;
extern const Rectangle HISTORY_TEXT_AREA;
extern const unsigned int HISTORY_TEXT_LINE_SPACING;
extern const Rectangle HISTORY_SCROLLBAR_AREA;

} // namespace Multiplayer::GameSetup::Chat

extern const Rectangle POLITY_COUNT_BUTTON;
extern const Rectangle RANDOM_CIVILISATION_BUTTON;

} // namespace Multiplayer::GameSetup

} // namespace Multiplayer

namespace SelectionListScreen {

namespace Heading {

extern const Rectangle SECTION;
extern const Rectangle TEXT;

} // namespace SelectionListScreen::Heading

namespace ShortHeading {

extern const Rectangle SECTION;
extern const Rectangle TEXT;

} // namespace SelectionListScreen::ShortHeading

namespace Description {

extern const Rectangle SECTION;
extern const Rectangle TEXT_BOX;
extern const Rectangle TEXT;
extern const Rectangle SCROLLBAR;

} // namespace SelectionListScreen::Description

namespace List {

extern const Rectangle SECTION;
extern const Rectangle SLOT_AREA;
extern const Rectangle SLOTS;
extern const Rectangle SCROLLBAR;

} // namespace SelectionListScreen::List

namespace LongList {

extern const Rectangle SECTION;
extern const Rectangle SLOT_AREA;
extern const Rectangle SLOTS;
extern const Rectangle SCROLLBAR;

} // namespace SelectionListScreen::LongList

namespace Buttons {

extern const Rectangle SECTION;
extern const Rectangle BUTTON_ROW;
extern const Rectangle START_BUTTON;
extern const Rectangle BACK_BUTTON;

} // namespace SelectionListScreen::Buttons

} // namespace SelectionListScreen

namespace ScenarioList {

const auto HEADING_AREA = BOUNDS.internal(
  {
    .width = BOUNDS.width(),
    .height = 172,
  }
);

const auto DESCRIPTION_AREA
  = BOUNDS
  .inner(0, HEADING_AREA.height(), 0, 0)
  .internal({ .width = BOUNDS.width(), .height = 148 });

const auto LIST_AREA
  = BOUNDS
  .inner(0, HEADING_AREA.height() + DESCRIPTION_AREA.height(), 0, 0)
  .internal({ .width = BOUNDS.width(), .height = 280 });

} // namespace ScenarioList

namespace TutorialList {

const auto HEADING_AREA = BOUNDS.internal(
  { .width = BOUNDS.width(), .height = 172 }
);

const auto DESCRIPTION_AREA
  = BOUNDS
  .inner(0, HEADING_AREA.height(), 0, 0)
  .internal({ .width = BOUNDS.width(), .height = 104 });

const auto LIST_AREA
  = BOUNDS
  .inner(0, HEADING_AREA.height() + DESCRIPTION_AREA.height(), 0, 0)
  .internal({ .width = BOUNDS.width(), .height = 324 });

} // namespace TutorialList

namespace Report {

const auto AREA = VIEWPORT.inner(6);

namespace Villages {

namespace Towns {

const auto AREA = Report::AREA.internal(
  {
    .width = Report::AREA.width(),
    .height = 301,
  }
);

const auto VILLAGERS_COLUMN
  = AREA
  .inner(184, 0, 0, 0)
  .internal({ .width = 14, .height = AREA.height() });

const auto PEASANTS_COLUMN
  = AREA
  .inner(250, 0, 0, 0)
  .internal({ .width = 14, .height = AREA.height() });

const auto UPPER_TOTAL_AREA
  = AREA
  .inner(0, 0, 0, 20)
  .internal(
    {
      .width = AREA.width(),
      .height = 19,
    },
    HorizontalAlignment::Centre,
    VerticalAlignment::Bottom
  );
const auto UPPER_TOTAL_TEXT_AREA
  = UPPER_TOTAL_AREA
  .inner(2, 2, 3, 3)
  .inner(7, 0);

const auto SURPLUS_TEXT_AREA
  = UPPER_TOTAL_TEXT_AREA
  .inner(360, 0, 0, 0)
  .internal({ .width = 200, .height = 16 });

} // namespace Report::Villages::Towns

} // namespace Report::Villages

namespace Rank {

namespace Scores {

const Size SIZE = { .width = Report::AREA.width(), .height = 151 };
const auto AREA
  = Report::AREA.inner(0, 226, 0, 0)
  .internal(SIZE);

const auto COMPARISON_AREA = AREA.inner(372, 0, 0, 0);
const auto COMPARISON_TEXT_AREA = COMPARISON_AREA.inner(6);

constexpr auto COLUMN_GAP = 8;

const auto COMPARISON_SCORE_COLUMN = COMPARISON_TEXT_AREA.internal(
  { .width = 40, .height = COMPARISON_TEXT_AREA.height() }
);
const auto COMPARISON_SCORE_DIFFERENCE_COLUMN
  = COMPARISON_TEXT_AREA
  .inner(COMPARISON_SCORE_COLUMN.width() + COLUMN_GAP, 0, 0, 0)
  .internal({ .width = 56, .height = COMPARISON_TEXT_AREA.height() });

const auto COMPARISON_BUTTON
  = COMPARISON_TEXT_AREA
  .outer(0, 0, 0, 4)
  .internal(
    { .width = COMPARISON_TEXT_AREA.width(), .height = 40 },
    HorizontalAlignment::Centre,
    VerticalAlignment::Bottom
  );

} // namespace Report::Rank::Scores

} // namespace Report::Rank

} // namespace Report

namespace MilitaryReport {

namespace UnitList {

const auto AREA = Report::AREA.inner(0, 246, 0, 0);

namespace UnitCost {

const auto COLUMN
  = AREA.inner(180, 0, 0, 0)
  .internal({ .width = 100, .height = AREA.height() });
const auto COLUMN_CONTENTS = COLUMN.internal(
  { .width = 40, .height = AREA.height() },
  HorizontalAlignment::Centre
);

} // namespace MilitaryReport::UnitList::UnitCost

namespace TotalCost {

const auto COLUMN
  = AREA.inner(390, 0, 0, 0)
  .internal({ .width = 150, .height = AREA.height() });
const auto COLUMN_CONTENTS = COLUMN.inner(12, 0);
const auto VALUE = COLUMN_CONTENTS.internal(
  { .width = 70, .height = AREA.height() },
  HorizontalAlignment::Left
);
const auto PERCENTAGE = COLUMN_CONTENTS.internal(
  { .width = 50, .height = AREA.height() },
  HorizontalAlignment::Right
);

} // namespace MilitaryReport::UnitList::TotalCost

} // namespace MilitaryReport::UnitList

} // namespace MilitaryReport

constexpr Ambition::UserInterface::Size SAVE_SLOT_SIZE = {
  .width = 538,
  .height = 62,
};
constexpr Ambition::UserInterface::Size SAVE_INFORMATION_TEXT_AREA_SIZE = {
  .width = 190,
  .height = 17,
};

inline Rectangle infoPaneContents() {
  return Rectangle::fromPixel({ VideoLayout::sidebarOffset() + 585, 265 }, 205, 325);
}

inline Rectangle lowerButtonRow() {
  const auto pane = infoPaneContents();
  return pane.outer(0, 1).internal(
    { pane.width(), BUTTON_SIZE_WITH_SHADOW.height },
    HorizontalAlignment::Left,
    VerticalAlignment::Bottom
  );
}

inline Rectangle assassinationButton() {
  return lowerButtonRow().internal(
    BUTTON_SIZE_WITH_SHADOW,
    HorizontalAlignment::Left,
    VerticalAlignment::Bottom
  );
}

inline Rectangle cancelButton() {
  return lowerButtonRow().internal(
    BUTTON_SIZE_WITH_SHADOW,
    HorizontalAlignment::Right,
    VerticalAlignment::Bottom
  );
}

inline Rectangle rallyPointButton() {
  const auto origin = infoPaneContents().start;
  return Rectangle::fromPixel({ origin.left + 29, origin.top }, 24, 20);
}

namespace TitleScreen {

extern const Rectangle FEEDBACK_LINK;
extern const Rectangle FEEDBACK_LINK_CLICK_AREA;

} // namespace TitleScreen

extern const Rectangle LOCALE_BUTTON;
extern const Rectangle LOCALE_BUTTON_CLICK_AREA;

const auto DISCORD_BUTTON = BOUNDS
  .inner(4)
  .internal(
    { .width = 132, .height = 20 },
    HorizontalAlignment::Left,
    VerticalAlignment::Bottom
  );
const auto DISCORD_BUTTON_CLICK_AREA = DISCORD_BUTTON.outer(4, 2, 4, 4);


Size bitmapSize(
  const char* bitmap
);

Scrollbar& createScrollbar(
  const Rectangle& scrollbarArea,
  const Rectangle& detectionArea,
  const int windowSize,
  const int itemCount
);

void destroyScrollbar(
  Scrollbar& scrollbar
);

bool detectMouseClick(
  const Rectangle area
);

bool detectScrollbar(
  Scrollbar& scrollbar
);

void displayScrollbar(
  Scrollbar& scrollbar
);

void draw7kaaScrollbar(
  SlideVBar *scrollbar,
  const int _UNUSED
);

bool drawInformationPanel(
  const Rectangle& bounds,
  const Rectangle& buildingArea,
  const std::vector<std::string>& lines,
  const HorizontalAlignment alignment = HorizontalAlignment::Centre,
  Font& font = font_san,
  const int lineSpacing = 2
);

void drawRectangle(
  const Rectangle& rectangle,
  const int colourIndex = V_BLACK
);

void drawPanel(
  const Rectangle rectangle
);

std::string keyString(
  const unsigned int keyCode
);

Pixel fromWorldPoint(
  Ambition::Coordinates::Point worldPoint,
  Ambition::Coordinates::Rectangle viewport = Ambition::Coordinates::viewport()
);

enum ScrollButtonDirection { Up, Down };
void initScrollButton(
  Button3D& scrollButton,
  const UserInterface::Rectangle& scrollButtonLocation,
  const ScrollButtonDirection direction
);

int lineCount(
  Font& font,
  std::string_view text,
  const Rectangle area,
  const int lineSpacing = 2
);

unsigned int linesOfTextWithin(
  const Font& font,
  const Rectangle& area,
  const int lineSpacing = 2
);

bool mouseCursorInArea(
  const Rectangle area
);

void moveScrollbar(
  Scrollbar& scrollbar,
  const Rectangle& scrollbarArea,
  const Rectangle& detectionArea,
  const int windowSize,
  const int itemCount
);

HorizontalAlignment oppositeAlignment(
  const HorizontalAlignment alignment
);

void printFieldText(
  GetA& _7kaaField,
  Font& font,
  const Rectangle& area,
  const HorizontalAlignment textAlignment = HorizontalAlignment::Left
);

void printParagraph(
  Font& font,
  const std::string text,
  const Rectangle area,
  const int lineSpacing = 2,
  const Clear clear = Clear::None,
  const HorizontalAlignment horizontalAlignment = HorizontalAlignment::Left,
  const VerticalAlignment verticalAlignment = VerticalAlignment::Top,
  const int linesToSkip = 0
);

void printText(
  Font& font,
  const std::string text,
  const Rectangle area,
  const Clear clear = Clear::None,
  const HorizontalAlignment horizontalAlignment = HorizontalAlignment::Left,
  const VerticalAlignment verticalAlignment = VerticalAlignment::Top,
  const Rectangle& bounds = bufferBounds(*vga.active_buf),
  char* const destination = vga.active_buf->buf_ptr(),
  const int destinationPitch = vga.active_buf->buf_pitch()
);

void resetState(
);

int scrollbarPosition(
  const Scrollbar& scrollbar
);

void updateScrollbar(
  Scrollbar& scrollbar,
  const int itemCount
);

} // namespace Ambition::UserInterface
