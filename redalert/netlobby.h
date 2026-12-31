#ifndef NETLOBBY_H
#define NETLOBBY_H

#include "ipxaddr.h"

struct GlobalPacketType;

/*
** Sends the lobby over the network and turns it into a game. The host calls the first group, and the other players the
** second.
*/

/*
** Starts a new lobby with only this player.
*/
void Host_Lobby();

/*
** Copies the players and settings of the dialog into the lobby.
*/
void Update_Hosted_Lobby();

/*
** Sends the lobby to the players that don't have the latest one yet. Call this all the time.
*/
void Send_Lobby();

/*
** Handles a NET_LOBBY_REQUEST message.
*/
void Receive_Lobby_Request(GlobalPacketType const& packet, int length, IPXAddressClass& address);

/*
** Handles a NET_LOBBY_STATE message, and tells the host that it has arrived. Returns true if the map or the options have
** changed.
*/
bool Receive_Lobby_State(GlobalPacketType const& packet, int length);

/*
** Hands the lobby to the spawner, just before the scenario is loaded. Returns false if that isn't possible.
*/
bool Start_Lobby_Game();

#endif
