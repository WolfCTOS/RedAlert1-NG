//
// Copyright 2020 Electronic Arts Inc.
//
// TiberianDawn.DLL and RedAlert.dll and corresponding source code is free
// software: you can redistribute it and/or modify it under the terms of
// the GNU General Public License as published by the Free Software Foundation,
// either version 3 of the License, or (at your option) any later version.

// TiberianDawn.DLL and RedAlert.dll and corresponding source code is distributed
// in the hope that it will be useful, but with permitted additional restrictions
// under Section 7 of the GPL. See the GNU General Public License in LICENSE.TXT
// distributed with this program. You should have received a copy of the
// GNU General Public License along with permitted additional restrictions
// with this program. If not, see https://github.com/electronicarts/CnC_Remastered_Collection

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Command & Conquer                                            *
 *                                                                                             *
 *                     $Archive:: /Sun/WSPUDP.h                                               $*
 *                                                                                             *
 *                      $Author:: Joe_b                                                       $*
 *                                                                                             *
 *                     $Modtime:: 8/05/97 6:45p                                               $*
 *                                                                                             *
 *                    $Revision:: 3                                                           $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#ifndef WSPUDP_H
#define WSPUDP_H

#include "wsproto.h"
#include "sockets.h"

/*
** Class to allow access to UDP specific portions of the Winsock interface.
**
*/
class UDPInterfaceClass : public WinsockInterfaceClass
{

public:
    UDPInterfaceClass(void);
    virtual ~UDPInterfaceClass(void);

#if defined _WIN32 && !defined SDL_BUILD
    virtual int Message_Handler(HWND window, UINT message, UINT wParam, LONG lParam);
#else
    virtual int Message_Handler();
#endif
    virtual bool Open_Socket(SOCKET socketnum);
    virtual void Set_Broadcast_Address(void* address);
    virtual void Broadcast(void* buffer, int buffer_len);

    virtual ProtocolEnum Get_Protocol(void)
    {
        return (PROTOCOL_UDP);
    };

    virtual int Protocol_Event_Message(void)
    {
        return (WM_UDPASYNCEVENT);
    };

protected:
    /*
    ** Local port to bind the socket to. Zero lets the system pick a free one.
    */
    virtual unsigned short Local_Port(void) const;

    /*
    ** Turns a queued packet into the datagram to send and the socket address to send it to. Returns the length of the
    ** datagram, or zero if the packet has no valid destination and should be dropped.
    */
    virtual int Encode_Packet(const WinsockBufferType& packet, unsigned char* datagram, struct sockaddr_in& to) const;

    /*
    ** Turns a received datagram into a packet, in place, and fills in the 64 byte address the game knows the sender by.
    ** Returns the length of the packet, or zero if the datagram should be ignored.
    */
    virtual int
    Decode_Packet(unsigned char* datagram, int length, const struct sockaddr_in& from, unsigned char* address);

    /*
    ** Largest number of bytes that Encode_Packet can add to a packet.
    */
    enum
    {
        MAX_PACKET_HEADER = 16
    };

private:
    void Receive_Datagram(int length, const struct sockaddr_in& from);

    /*
    ** Address to use when broadcasting a packet.
    */
    DynamicVectorClass<unsigned char*> BroadcastAddresses;

    /*
    ** List of local addresses.
    */
    DynamicVectorClass<unsigned char*> LocalAddresses;
};

#endif