/*
 * Seven Kingdoms: Ambition
 *
 * Copyright 2026 Tim Sviridov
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
 * Implementation file for _7kaaAmbitionInterface::Lobby.
 */

#define _AMBITION_IMPLEMENTATION
#include "lobby.hh"

#include <map>
#include <SDL2/SDL_clipboard.h>

#include "ConfigAdv.h"
#include "gettext.h"
#include "KEY.h"
#include "multiplayer.h"
#include "OBOX.h"
#include "OCONFIG.h"
#include "OGETA.h"
#include "OREMOTE.h"
#include "session_desc.h"

#include "Ambition_config.hh"
#include "Ambition_error_handling.hh"
#include "Ambition_remote.hh"
#include "Ambition_user_interface.hh"
#include "Ambition_vga.hh"
#include "format.hh"


namespace _7kaaAmbitionInterface::Lobby {

constexpr auto DRAFT_BUFFER_SIZE = 1024;
constexpr auto FILE_EXTENSION_SIZE = 4;
constexpr auto NULL_TERMINATOR_SIZE = sizeof('\0');
constexpr auto REFRESH_MESSAGES_AREA = 0x1 << 1;
constexpr auto REFRESH_MESSAGE_DRAFT_AREA = 0x1 << 2;

const std::map<
  PlayerStatusTransition,
  std::string
> PLAYER_STATUS_TRANSITION_MESSAGES = {
  {
    RefusedVersion,
    /* TRANSLATORS: These ones are preceded by the player name, and are used in
     * the multiplayer lobby. */
    N_("attempted to join the game, but has a mismatching version.>"),
  },
  {
    RefusedFull,
    N_("was unable to join the game, because it is already full.>")
  },
  {
    RefusedAuthorisation,
    N_("attempted to join the game, but did not provide the correct password.>"),
  },
  { Connected, N_("joined the game.>") },
  {
    RefusedSaveFileRequired,
    N_("attempted to join the game, but did not choose a save file.>"),
  },
  {
    RefusedNoSaveFileRequired,
    N_("attempted to join the game, but was trying to load a save file.>"),
  },
  {
    RefusedSaveFileMismatch,
    N_("attempted to join the game, but did not choose a matching save file.>"),
  },
  { Disconnected, N_("has left the game.>") },
  { Ready, N_("is ready to start.>") },
  { Unready, N_("is no longer ready to start.>") },
};


Ambition::UserInterface::Scrollbar* messageScrollbar;
std::vector<Ambition::Remote::LobbyChatMessage> chatMessages;
char messageDraftBuffer[DRAFT_BUFFER_SIZE];
std::array<
  char,
  FilePath::MAX_FILE_PATH - FILE_EXTENSION_SIZE + NULL_TERMINATOR_SIZE
> saveNameBuffer;

std::map<
  unsigned int,
  std::string
> playerNames;


bool playerInformationMissing(
  const PID_TYPE* const playerIds,
  const int playerCount
);

void updateChatHistoryScrollbar(
);


bool canStartNewMultiplayerGameWith(
  const bool _7kaaCalculation,
  const int playerCount
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return _7kaaCalculation;
  }

  assume(playerCount > 0);

  if (playerCount == 1) {
    return (
      box.ask(
        _("There are no other players in this lobby.  You are about to start a"
          " multiplayer game by yourself."
          "\nAre you sure that you want to proceed?"
        ),
        _("Yes")
      )
    );
  }

  return _7kaaCalculation;
}

std::string checksumMismatchMessage(
  const std::string _7kaaCalculation
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return _7kaaCalculation;
  }

  SDL_SetClipboardText(Ambition::DirectoryPath::config().string().c_str());

  return Ambition::Vga::checksumMismatchExtraMessage();
}

bool configFlagsMatch(
  const unsigned int incomingClientFlags,
  const bool _7kaaCalculation
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return _7kaaCalculation;
  }

  /* Ignore the checksum flag because the checksum will be sent and compared
   * anyway; but otherwise the error message (about the version not matching) is
   * misleading. */
  return (
    (incomingClientFlags & ~ConfigAdv::FLAG_CKSUM_REQ)
    == (config_adv.flags & ~ConfigAdv::FLAG_CKSUM_REQ)
  );
}

void deinitialiseChatMessaging(
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  chatMessages.clear();
  playerNames.clear();
  Ambition::UserInterface::destroyScrollbar(*messageScrollbar);
}

bool detectChatMessaging(
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return false;
  }

  return Ambition::UserInterface::detectScrollbar(*messageScrollbar);
}

void detectMessageField(
  GetA& _7kaaInputField,
  const unsigned int keyCode,
  long& refreshFlag
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  if(keyCode == KEY_RETURN && _7kaaInputField.input_field[0] != '\0') {
    Ambition::Remote::sendLobbyChatMessage(
      ::config.player_name,
      _7kaaInputField.input_field,
      BROADCAST_PID,
      chatMessages
    );
    refreshFlag |= REFRESH_MESSAGES_AREA;
    updateChatHistoryScrollbar();

    _7kaaInputField.clear();
    refreshFlag |= REFRESH_MESSAGE_DRAFT_AREA;
  }
}

void displayChatMessages(
  DynArray& _7kaaMessageList,
  long& refreshFlag
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  if (!(refreshFlag & REFRESH_MESSAGES_AREA)) {
    return;
  }

  Ambition::Remote::decode7kaaMessageList(_7kaaMessageList, chatMessages);
  updateChatHistoryScrollbar();

  Ambition::Vga::displayLobbyChat(
    chatMessages,
    Ambition::UserInterface::scrollbarPosition(*messageScrollbar)
  );
  Ambition::UserInterface::displayScrollbar(*messageScrollbar);

  refreshFlag &= ~REFRESH_MESSAGES_AREA;
}

void displayMessageField(
  GetA& _7kaaInputField,
  long& refreshFlag
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  Ambition::UserInterface::printFieldText(
    _7kaaInputField,
    Ambition::UserInterface::Multiplayer::GameSetup::Chat::FONT,
    Ambition::UserInterface::Multiplayer::GameSetup::Chat::DRAFT_TEXT_AREA
  );

  constexpr auto REFRESH_DRAFT_AREA = 0x1 << 2;
  refreshFlag &= ~REFRESH_DRAFT_AREA;
}

void initialiseChatMessaging(
  GetA& _7kaaInputField
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  messageDraftBuffer[0] = '\0';
  chatMessages.clear();
  playerNames.clear();

  using namespace Ambition::UserInterface::Multiplayer::GameSetup;

  _7kaaInputField.init(
    Chat::DRAFT_TEXT_AREA.start.left,
    Chat::DRAFT_TEXT_AREA.start.top,
    Chat::DRAFT_TEXT_AREA.end.left,
    messageDraftBuffer,
    sizeof(messageDraftBuffer) - NULL_TERMINATOR_SIZE,
    &Chat::FONT,
    _7kaaInputField.align_flag,
    _7kaaInputField.esc_key_flag,
    _7kaaInputField.hide_flag
  );

  constexpr auto INITIALLY_EMPTY = 0;
  messageScrollbar = &Ambition::UserInterface::createScrollbar(
    Chat::HISTORY_SCROLLBAR_AREA,
    Chat::AREA,
    Ambition::UserInterface::linesOfTextWithin(
      Chat::FONT,
      Chat::HISTORY_TEXT_AREA,
      Chat::HISTORY_TEXT_LINE_SPACING
    ),
    INITIALLY_EMPTY
  );
}

void initialiseSaveNameField(
  GetA& _7kaaInputField,
  const char* const _previousSaveFileName
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  saveNameBuffer[0] = '\0';

  const std::string previousSaveFileName{_previousSaveFileName ?: ""};
  if (!previousSaveFileName.empty()) {
    constexpr auto AUTO_NAME = "AUTO.SVM";
    constexpr auto AUTO2_NAME = "AUTO2.SVM";
    if (previousSaveFileName.compare(AUTO_NAME)
      && previousSaveFileName.compare(AUTO2_NAME)
    ) {
      const auto separatorPosition = previousSaveFileName.find_last_of('.');
      assume(separatorPosition != std::string::npos && separatorPosition > 0);
      snprintf(
        saveNameBuffer.data(),
        std::min(
          saveNameBuffer.size() - NULL_TERMINATOR_SIZE,
          previousSaveFileName.length()
        ),
        "%s",
        previousSaveFileName.substr(0, separatorPosition).c_str()
      );
    }
  }

  if (saveNameBuffer[0] == '\0') {
    constexpr char DEFAULT_NAME[] = "MULTI";
    snprintf(
      saveNameBuffer.data(),
      saveNameBuffer.size() - NULL_TERMINATOR_SIZE,
      DEFAULT_NAME
    );
  }

  using Ambition::UserInterface::Multiplayer::SAVE_NAME_TEXT_AREA;
  _7kaaInputField.init(
    SAVE_NAME_TEXT_AREA.start.left,
    SAVE_NAME_TEXT_AREA.start.top,
    SAVE_NAME_TEXT_AREA.end.left,
    saveNameBuffer.data(),
    sizeof(saveNameBuffer) - NULL_TERMINATOR_SIZE,
    _7kaaInputField.font_ptr,
    _7kaaInputField.align_flag,
    _7kaaInputField.esc_key_flag,
    _7kaaInputField.hide_flag
  );
}

bool readyPossible(
  const PID_TYPE* const playerIds,
  const int playerCount
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return true;
  }

  if (playerInformationMissing(playerIds, playerCount)) {
    if (remote.is_host) {
      box.msg(
        _(
          "Unable to start the game with missing player information"
          " (?anonymous?).  Ask these players to leave and rejoin."
        )
      );
    } else {
      box.msg(
        _(
          "Unable to start the game with missing player information"
          " (?anonymous?).  Try leaving and rejoining."
        )
      );
    }
    return false;
  }

  return true;
}

void recheckPlayerInformation(
  const PID_TYPE* const playerIds,
  const int playerCount,
  int& readyFlag,
  char* const playersReady,
  long& refreshFlag
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  if (playerInformationMissing(playerIds, playerCount)) {
    auto playerId = 0;
    for(playerId = 0;
        playerId < playerCount
          && playerIds[playerId] != mp_obj.get_my_player_id();
        playerId++);
    assume(playerId < playerCount);

    playersReady[playerId] = readyFlag = false;

    constexpr auto MGOPTION_PLAYERS = 0x1 << 0;
    refreshFlag |= MGOPTION_PLAYERS;

    Ambition::Remote::sendPlayerUnready();
  }
}

void removePlayerName(
  const unsigned int _7kaaPlayerId
) {
  playerNames.erase(_7kaaPlayerId);
}

const char* saveName(
  const char* const _7kaaCalculation
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return _7kaaCalculation;
  }

  return saveNameBuffer.data();
}

void sendChatHistory(
  unsigned const int _7kaaPlayerId
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  if (!remote.is_host) {
    return;
  }

  Ambition::Remote::sendLobbyChatHistory(_7kaaPlayerId, chatMessages);
}

void sendPlayerNotification(
  const PlayerStatusTransition transition,
  const unsigned int _7kaaPlayerId,
  long& refreshFlag
) {
  const auto nameIterator = playerNames.find(_7kaaPlayerId);
  const auto name
    = nameIterator != playerNames.cend()
    ? nameIterator->second
    : _("{unknown player}");
  sendPlayerNotification(transition, name, refreshFlag);
}
void sendPlayerNotification(
  const PlayerStatusTransition transition,
  const std::string name,
  long& refreshFlag
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  if (!remote.is_host) {
    return;
  }

  assume(PLAYER_STATUS_TRANSITION_MESSAGES.contains(transition));
  Ambition::Remote::sendLobbyChatMessage(
    format("<%s", name.c_str()),
    PLAYER_STATUS_TRANSITION_MESSAGES.at(transition),
    BROADCAST_PID,
    chatMessages
  );
  refreshFlag |= REFRESH_MESSAGES_AREA;

  updateChatHistoryScrollbar();
}

void setPlayerName(
  const unsigned int _7kaaPlayerId,
  const std::string name
) {
  playerNames.insert_or_assign(_7kaaPlayerId, name);
}

void updateSaveFileName(
  const SessionDesc* const _7kaaSession
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return;
  }

  constexpr char DEFAULT_NAME[] = "MULTI.SVM";
  if (strncmp(
      remote.save_file_name,
      DEFAULT_NAME,
      std::min(sizeof(remote.save_file_name), sizeof(DEFAULT_NAME))
    ) != 0) {
    return;
  }

  const auto now = std::chrono::zoned_time{
    std::chrono::current_zone(),
    std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now())
  }.get_local_time();
  snprintf(
    remote.save_file_name,
    std::min(sizeof(remote.save_file_name), sizeof(_7kaaSession->session_name)),
    "%s-%s.SVM",
    _7kaaSession->session_name,
    std::format("{:%Y-%m-%d-%H-%M-%S}", now).c_str()
  );
}

std::string versionMismatchMessage(
  const std::string _7kaaCalculation
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return _7kaaCalculation;
  }

  SDL_SetClipboardText(Ambition::DirectoryPath::config().string().c_str());

  return Ambition::Vga::versionMismatchExtraMessage();
}

/* Private functions. */

bool playerInformationMissing(
  const PID_TYPE* const playerIds,
  const int playerCount
) {
  if (!Ambition::config.enhancementsAvailable()) {
    return false;
  }

  for (auto i = 0; i < playerCount; ++i) {
    const auto playerInformation = mp_obj.search_player(playerIds[i]);
    if (!playerInformation) {
      return true;
    }
  }
  return false;
}

void updateChatHistoryScrollbar(
) {
  using namespace Ambition::UserInterface::Multiplayer::GameSetup;

  Ambition::UserInterface::updateScrollbar(
    *messageScrollbar,
    Ambition::Remote::messagesTotalLineCount(chatMessages)
  );
}

} // namespace _7kaaAmbitionInterface::Lobby
