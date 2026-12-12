// GRID0+ Toolbox, finding a GRID0+ LAN relay on the home network.
//
// The relay (tools/lan-relay/grid0_relay.py in the grid0plus repo) is a small program a player runs on a PC
// in the same network, which carries the console's TCP through the PC's own route or VPN. The Toolbox finds
// it with one UDP broadcast, so the player never types an address.
#ifndef GRID0PLUS_RELAY_H
#define GRID0PLUS_RELAY_H

#include <stdbool.h>
#include <stddef.h>

#define GRID0PLUS_RELAY_PORT 47625
#define GRID0PLUS_RELAY_REQUEST "GRID0PLUS-RELAY? v1"
#define GRID0PLUS_RELAY_MAX 4

typedef struct {
    char ip[16];        // dotted quad, the address the answer came from
    char name[48];      // the PC's name, for the player to recognise it
    char via[64];       // "direct" or the VPN proxy the relay uses
} Grid0plusRelay;

// Parses one answer ("GRID0PLUS-RELAY! v1\nname=..\nserver=..\nports=..\nvia=..\n"). Fills name and via (ip is the
// caller's: it is the packet's source). False when it is not a v1 answer or does not serve port 443.
bool relay_parse_reply(const char *data, size_t len, Grid0plusRelay *out);

// Broadcasts the request and collects up to `max` distinct relays for `wait_ms`. Returns how many answered.
int relay_discover(Grid0plusRelay *out, int max, int wait_ms);

#endif
