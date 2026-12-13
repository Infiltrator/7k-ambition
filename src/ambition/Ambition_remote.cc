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
 * Implementation file for Ambition::Remote.
 */

#include "Ambition_remote.hh"

#include <cstdio>
#include <numeric>
#include <format>

#define _AMBITION_IMPLEMENTATION
#include "pragma_silence_7kaa_warnings.hh"
#include "gettext.h"
#include "multiplayer.h"
#include "OCRC_STO.h"
#include "ODYNARR.h"
#include "OFONT.h"
#include "OGFILE.h"
#include "OREMOTE.h"
#include "OWORLD.h"
#pragma GCC diagnostic pop

#include "Ambition_config.hh"
#include "Ambition_control.hh"
#include "Ambition_error_handling.hh"
#include "Ambition_user_interface.hh"


namespace Ambition {

namespace Remote {

/* These have to be the exact same as the definitions in OGAMEMP.cpp.
 *
 * Why not just have one definition in a header file to be included instead of
 * multiple definitions in multiple source files, you ask?  Yes.
 */
constexpr auto CONTENT_SIZE = 61;
constexpr auto CHAT_MESSAGE_ID = 0x1f5a0017;
struct MpStructChatMsg {
  uint32_t msg_id;
  char sender[MP_FRIENDLY_NAME_LEN + 1] {"\0"};
  char content[CONTENT_SIZE] {"\0"};

  MpStructChatMsg(
    const std::string fromName,
    const std::string message
  ) : msg_id(CHAT_MESSAGE_ID) {
    std::snprintf(sender, sizeof(sender), "%s", fromName.c_str());
    std::snprintf(content, sizeof(content), "%s", message.c_str());
  }
};
constexpr auto UNREADY_MESSAGE_ID = 0x1f5a0015;
struct MpStructPlayerUnready {
  uint32_t msg_id;
  PID_TYPE playerId;
  MpStructPlayerUnready(
    PID_TYPE playerId
  ) : msg_id(UNREADY_MESSAGE_ID),
      playerId(playerId) {
  }
};


constexpr auto MULTIPART_SIGNATURE = '\37';
constexpr auto NULL_TERMINATOR_SIZE = 1;

constexpr auto MULTIPART_SIGNATURE_SIZE = sizeof(MULTIPART_SIGNATURE);
constexpr auto PARTIAL_IDENTIFIER_SIZE = 1;
constexpr auto CHECKSUM_SIZE = sizeof(ChatMessageChecksum);
constexpr auto REMAINING_COUNT_SIZE = 1;
constexpr auto MULTIPART_HEADER_SIZE
  = MULTIPART_SIGNATURE_SIZE
  + PARTIAL_IDENTIFIER_SIZE
  + CHECKSUM_SIZE
  + REMAINING_COUNT_SIZE;
constexpr auto HEADER_START_POSITION
  = sizeof(MpStructChatMsg::sender) - MULTIPART_HEADER_SIZE;


ChatMessageChecksum calculateChecksum(
  uint8_t partialIdentifier,
  std::string_view sender,
  std::string_view contents
);

LobbyChatMessage& getLobbyChatMessage(
  std::vector<LobbyChatMessage>& lobbyChatMessages,
  std::string_view sender,
  const bool hasMultipartHeader,
  const uint8_t partialIdentifier = 0,
  const ChatMessageChecksum checksum = 0
);


bool LobbyChatMessage::completed(
) const {
  return (
    hasMultipartHeader
    && std::all_of(
      fragments.cbegin(),
      fragments.cend(),
      [](const auto& fragment) {
        return fragment.size() > 0;
      }
    )
  );
}

void LobbyChatMessage::rebuildContents(
) {
  contents.clear();

  if (completed() && !testChecksum()) {
    contents = _("{message corrupted}");
  }

  contents += rawContents();

  lineCount = UserInterface::lineCount(
    UserInterface::Multiplayer::GameSetup::Chat::FONT,
    sender + ": " + contents,
    UserInterface::Multiplayer::GameSetup::Chat::HISTORY_TEXT_AREA,
    UserInterface::Multiplayer::GameSetup::Chat::HISTORY_TEXT_LINE_SPACING
  );
}

bool LobbyChatMessage::testChecksum(
) const {
  return (
    checksum == calculateChecksum(
      partialIdentifier,
      sender,
      rawContents()
    )
  );
}


std::string LobbyChatMessage::rawContents(
) const {
  return std::reduce(
    fragments.crbegin(),
    fragments.crend(),
    std::string{},
    [](const auto& accumulator, const auto& fragment) {
      return (
        accumulator
        + (fragment.size() > 0 ? fragment : _("{missing part}"))
      );
    }
  );
}


void decode7kaaMessageList(
  DynArray& _7kaaMessageList,
  std::vector<LobbyChatMessage>& lobbyChatMessages
) {
  for (auto i = 1; i <= _7kaaMessageList.size(); i++) {
    const auto base7kaaMessage
      = static_cast<MpStructChatMsg*>(_7kaaMessageList.get(i));

    const auto senderStringLength
      = strnlen(base7kaaMessage->sender, sizeof(base7kaaMessage->sender));

    if (senderStringLength > HEADER_START_POSITION
      || (base7kaaMessage->sender[HEADER_START_POSITION]
        != MULTIPART_SIGNATURE)
    ) {
      auto& message = getLobbyChatMessage(
        lobbyChatMessages,
        base7kaaMessage->sender,
        false
      );
      message.fragments = { base7kaaMessage->content };
      message.rebuildContents();
      continue;
    }

    const auto partialIdentifier = static_cast<uint8_t>(
      base7kaaMessage->sender[HEADER_START_POSITION + 1]
    );
    const auto checksum
      = static_cast<uint8_t>(
        base7kaaMessage->sender[HEADER_START_POSITION + 2]
      ) + (static_cast<uint8_t>(
          base7kaaMessage->sender[HEADER_START_POSITION + 3]
        ) << 8
      );
    unsigned int remainingCount
      = base7kaaMessage->sender[HEADER_START_POSITION + 4];

    auto& message = getLobbyChatMessage(
      lobbyChatMessages,
      base7kaaMessage->sender,
      true,
      partialIdentifier,
      checksum
    );

    if (message.fragments.size() < remainingCount + 1) {
      message.fragments.resize(remainingCount + 1);
    }
    message.fragments[remainingCount] = base7kaaMessage->content;

    message.rebuildContents();
  }

  _7kaaMessageList.zap();
}

void desyncDetected(
) {
  if (Control::shouldSave() && Control::canSave()) {
    constexpr auto autosaveFileName = "AUTO.SVM";
    constexpr auto beforeDesyncFileName = "before-desync.SVM";
    Control::copySave(
      DirectoryPath::save(autosaveFileName) / autosaveFileName,
      DirectoryPath::save(beforeDesyncFileName) / beforeDesyncFileName
    );

    constexpr auto desyncFileName = "desync.SVM";
    Control::saveGame(desyncFileName);
  }

  if (remote.is_host) {
    Control::pauseGame();
  }
}

void disconnectionDetected(
) {
  if (Control::shouldSave() && Control::canSave()) {
    constexpr auto autosaveFileName = "AUTO.SVM";
    constexpr auto beforeDisconnectionFileName = "before-disconnection.SVM";
    Control::copySave(
      DirectoryPath::save(autosaveFileName) / autosaveFileName,
      DirectoryPath::save(beforeDisconnectionFileName) / beforeDisconnectionFileName
    );
  }

  if (remote.is_host) {
    Control::pauseGame();
  }
}

std::chrono::hh_mm_ss<std::chrono::minutes> extractSenderTimestamp(
  std::string_view sender
) {
  assume(senderHasTimestamp(sender));

  std::istringstream ss{std::string(sender.substr(1, 5))};
  std::chrono::minutes parsedTimeOfDay;
  ss >> std::chrono::parse("%R", parsedTimeOfDay);
  assume(!ss.fail() && ss.peek() == std::char_traits<char>::eof());

  const auto now = std::chrono::system_clock::now();
  auto timestamp = std::chrono::floor<std::chrono::days>(now) + parsedTimeOfDay;
  if (timestamp > now) {
    timestamp -= std::chrono::days{1};
  }

  const auto localTime
    = std::chrono::zoned_time{std::chrono::current_zone(), timestamp}
    .get_local_time();

  return std::chrono::hh_mm_ss{
    std::chrono::floor<std::chrono::minutes>(
      localTime - std::chrono::floor<std::chrono::days>(localTime)
    )
  };
}

bool messageIsPlayerNotification(
  std::string_view sender,
  std::string_view contents
) {
  return (
    senderHasTimestamp(sender)
    && sender.length() > 9
    && sender[8] == '<'
    && contents.length() > 0
    && contents[contents.length() - 1] == '>'
  );
}

unsigned int messagesTotalLineCount(
  const std::vector<Ambition::Remote::LobbyChatMessage>& messageList
) {
  return std::transform_reduce(
    messageList.cbegin(),
    messageList.cend(),
    0,
    std::plus{},
    [](const auto& message) { return message.lineCount; }
  );
}

} // namespace Ambition::Remote

void printSyncError(
) {
  String errorMessage;
  errorMessage = "Sync error: ";
  errorMessage += crc_store.crc_error_string;

  font_news.disp(
    ZOOM_X1 + 10,
    ZOOM_Y1 + 42,
    errorMessage,
    MAP_X2
  );
}

namespace Remote {

bool senderHasTimestamp(
  std::string_view sender
) {
  return (
    sender.length() > 8
    && sender[0] == '['
    && sender[1] >= '0' && sender[1] <= '2'
    && sender[2] >= '0' && sender[2] <= '9'
    && sender[3] == ':'
    && sender[4] >= '0' && sender[4] <= '5'
    && sender[5] >= '0' && sender[5] <= '9'
    && sender[6] == ']'
    && sender[7] == ' '
  );
}

void sendLobbyChatHistory(
  const int _7kaaPlayerId,
  std::vector<LobbyChatMessage>& messageList
) {
  for (const auto& message : messageList) {
    sendLobbyChatMessage(
      message.sender,
      message.contents,
      _7kaaPlayerId,
      messageList
    );
  }
}

void sendLobbyChatMessage(
  const std::string from,
  const std::string contents,
  const uint32_t destination,
  std::vector<LobbyChatMessage>& messageList
) {
  std::vector<std::string> fragments;
  std::string::size_type position = 0;
  while(position < contents.length()) {
    constexpr auto MAXIMUM_CHARACTERS_PER_PACKET
      = CONTENT_SIZE - NULL_TERMINATOR_SIZE;

    auto substring = contents.substr(position, MAXIMUM_CHARACTERS_PER_PACKET);

    if (position + MAXIMUM_CHARACTERS_PER_PACKET < contents.length()) {
      constexpr auto MAXIMUM_CUTOFF = 20;
      constexpr auto MINIMUM_SPLIT_POSITION
        = MAXIMUM_CHARACTERS_PER_PACKET - MAXIMUM_CUTOFF;

      const auto splitPosition = substring.find_last_of(" -");
      if (splitPosition != std::string::npos
        && splitPosition > MINIMUM_SPLIT_POSITION
      ) {
        substring = contents.substr(
          position,
          splitPosition + (substring[splitPosition] == '-' ? 1 : 0)
        );
      }
    }

    fragments.push_back(substring);
    position += substring.length();
  }

  const auto now = std::chrono::system_clock::now();
  const std::chrono::hh_mm_ss utcTime{
    now - std::chrono::floor<std::chrono::days>(now)
  };

  const auto sender
    = (senderHasTimestamp(from)
      ? from
      : std::format("[{:%R}] {}", utcTime, from)
    ).substr(0, HEADER_START_POSITION - NULL_TERMINATOR_SIZE);

  const auto partialIdentifier = now.time_since_epoch().count() & 0xFF;
  const auto checksum = calculateChecksum(partialIdentifier, sender, contents);

  for (auto i = 0u; i < fragments.size(); i++) {
    const auto& fragment = fragments[i];

    MpStructChatMsg message(sender, fragment);

    message.sender[HEADER_START_POSITION - 1] = '\0';
    message.sender[HEADER_START_POSITION + 0] = MULTIPART_SIGNATURE;
    message.sender[HEADER_START_POSITION + 1]
      = static_cast<char>(partialIdentifier);
    message.sender[HEADER_START_POSITION + 2] = checksum & 0xFF;
    message.sender[HEADER_START_POSITION + 3] = checksum >> 8;
    message.sender[HEADER_START_POSITION + 4] = fragments.size() - i - 1;

    /* Send the message to the other players. */
    mp_obj.send(destination, &message, sizeof(message));
  }

  if (destination == BROADCAST_PID) {
    /* Bypass sending/receiving own message and add it in directly.  (Less than
     * ideal, but that's the way that 7kaa works.) */
    auto message = LobbyChatMessage{
      sender,
      false,
      { contents }
    };
    message.rebuildContents();
    messageList.push_back(message);
  }
}

void sendPlayerUnready(
) {
  MpStructPlayerUnready msgUnready{mp_obj.get_my_player_id()};
  mp_obj.send(BROADCAST_PID, &msgUnready, sizeof(msgUnready));
}

/* Private functions. */

ChatMessageChecksum calculateChecksum(
  uint8_t partialIdentifier,
  std::string_view sender,
  std::string_view contents
) {
  constexpr auto BUFFER_SIZE = 1024;
  uint8_t data[BUFFER_SIZE];
  const auto size
    = sizeof(partialIdentifier) + sender.length() + contents.length();
  assume(size <= BUFFER_SIZE);

  data[0] = partialIdentifier;
  memcpy(
    data + sizeof(partialIdentifier),
    sender.data(),
    sender.length()
  );
  memcpy(
    data + sizeof(partialIdentifier) + sender.length(),
    contents.data(),
    contents.length()
  );

  return SDL_crc16(0, data, size);
}

LobbyChatMessage& getLobbyChatMessage(
  std::vector<LobbyChatMessage>& lobbyChatMessages,
  std::string_view sender,
  const bool hasMultipartHeader,
  const uint8_t partialIdentifier,
  const ChatMessageChecksum checksum
) {
  const auto message
    = hasMultipartHeader
    ? std::find_if(
      lobbyChatMessages.rbegin(),
      lobbyChatMessages.rend(),
      [sender, partialIdentifier, checksum](const auto& message) {
        return (
          message.hasMultipartHeader
          && message.partialIdentifier == partialIdentifier
          && message.checksum == checksum
          && message.sender == sender
        );
      }
    ) : lobbyChatMessages.rend();

  if (message != lobbyChatMessages.rend()) {
    return *message;
  }

  lobbyChatMessages.push_back(
    { std::string{sender}, hasMultipartHeader, {}, partialIdentifier, checksum }
  );
  return lobbyChatMessages.back();
}

} // namespace Ambition::Remote

} // namespace Ambition
