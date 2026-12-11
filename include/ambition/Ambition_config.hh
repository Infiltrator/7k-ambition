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
 * Header file for Ambition::Config.
 */

#pragma once

#include <filesystem>
#include <string>

class Firm;


namespace Ambition {

/**
 * The high-level configuration information for Seven Kingdoms: Ambition.
 */
struct Config {
public:
  /**
	* A string representation of the current running mode.
	*/
  std::string modeString() const;

  /**
	* Whether the current running mode is compatible with 7kaa multiplayer.
	*/
  bool compatibleWith7kaa() const;
  /**
	* Whether the current running mode has enhancements available.
	*/
  bool enhancementsAvailable() const;

  enum class Mode {
    Classic,  /// Run everything the exact same as 7Kfans' 7kaa.
    Enhanced, /// Add enhancements that do not affect gameplay.
    Advanced, /// Add enhancements and bugfixes that may affect gameplay.
    /** Add all of the ambitious new features.  Arguably a different game to
	  * 7K:AA. */
	 Ambition,
  };

  /**
	* Set the running mode.
	*
	* \throws An error if unable to change modes due to the current state
	* (e.g. in the middle of a match.)
	*/
  void setMode(
	 const Mode mode
  );

  /**
   * The current running mode.
   */
  Mode currentMode() const;

private:
  Mode _mode {Mode::Enhanced};
};

/** The global Ambition Config. */
extern Config config;


/**
 * Detect whether the mode selection button was clicked and then run the mode
 * selection screen.
 *
 * @return Whether anything was drawn to the screen and it needs to be redrawn.
 */
bool detectModeSelectClick();

/**
 * Draw the current running mode onto the top-right of the screen.
 */
void drawModeInformation();

void report7kaaConfigLoadingErrors(
  const char* filename
);

void runLocaleSelectionScreen();

void set7kaaConfigOption(
  char* key,
  char* value,
  const int lineNumber
);

void setSetting(
  const std::string setting,
  const std::string value
);

bool shouldDrawFirmHitBar(
  const Firm* _7kaaFirm
);

void unsetSetting(
  const std::string setting
);

bool updateSettingsFile(
);


inline bool deleteSetting(
  const std::string setting
) {
  unsetSetting(setting);
  return updateSettingsFile();
}

inline bool saveSetting(
  const std::string setting,
  const std::string value
) {
  setSetting(setting, value);
  return updateSettingsFile();
}


namespace DirectoryPath {

std::filesystem::path config(
);

std::filesystem::path multiplayerSave(
);

std::filesystem::path replay(
);

std::filesystem::path save(
  const std::string filename
);

std::filesystem::path screenshot(
);

std::filesystem::path singleplayerSave(
);

} // namespace Ambition::DirectoryPath

} // namespace Ambition
