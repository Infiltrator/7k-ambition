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
 * Header file for _7kaaAmbitionInterface::Lobby.
 */

#pragma once

#include <string>

#include "MPTYPES.h"

class DynArray;
class GetA;
struct SessionDesc;


namespace _7kaaAmbitionInterface::Lobby {

enum PlayerStatusTransition {
  RefusedVersion,
  RefusedFull,
  RefusedAuthorisation,
  Connected,
  RefusedSaveFileRequired,
  RefusedNoSaveFileRequired,
  RefusedSaveFileMismatch,
  Disconnected,
  Ready,
  Unready,
};


bool canStartNewMultiplayerGameWith(
  const bool _7kaaCalculation,
  const int playerCount
);

std::string checksumMismatchMessage(
  const std::string _7kaaCalculation
);

bool configFlagsMatch(
  const unsigned int incomingClientFlags,
  const bool _7kaaCalculation
);

void deinitialiseChatMessaging(
);

bool detectChatMessaging(
);

void detectMessageField(
  GetA& _7kaaInputField,
  const unsigned int keyCode,
  long& refreshFlag
);

void displayChatMessages(
  DynArray& _7kaaMessageList,
  long& refreshFlag
);

void displayMessageField(
  GetA& _7kaaInputField,
  long& refreshFlag
);

void initialiseChatMessaging(
  GetA& _7kaaInputField
);

void initialiseSaveNameField(
  GetA& _7kaaInputField,
  const char* const  previousSaveFileName
);

bool readyPossible(
  const PID_TYPE* const playerIds,
  const int playerCount
);

void recheckPlayerInformation(
  const PID_TYPE* const playerIds,
  const int playerCount,
  int& readyFlag,
  char* const playersReady,
  long& refreshFlag
);

void removePlayerName(
  const unsigned int _7kaaPlayerId
);

const char* saveName(
  const char* const _7kaaCalculation
);

void sendChatHistory(
  const unsigned int _7kaaPlayerId
);

void sendPlayerNotification(
  const PlayerStatusTransition transition,
  const unsigned int _7kaaPlayerId,
  long& refreshFlag
);
void sendPlayerNotification(
  const PlayerStatusTransition transition,
  const std::string name,
  long& refreshFlag
);

void setPlayerName(
  const unsigned int _7kaaPlayerId,
  const std::string name
);

void updateSaveFileName(
  const SessionDesc* const _7kaaSession
);

std::string versionMismatchMessage(
  const std::string _7kaaCalculation
);

} // namespace _7kaaAmbitionInterface::Lobby

#ifndef _AMBITION_IMPLEMENTATION
/** Allow 7kaa to call using Ambition::*. */
namespace Ambition = _7kaaAmbitionInterface;
#endif
