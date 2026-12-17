// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../app_game/include/app_game.h"

/* Independent endpoint state. Only the agent advances rules. No radio dependencies. */
typedef struct {
    sd_game_t game;
    uint32_t revision;
} sd_peer_t;

typedef struct {
    uint8_t bytes[80];
} sd_packet_t;

typedef struct { uint8_t bytes[16]; } sd_command_t;
void sd_pack_command(sd_input_t input, uint16_t epoch, sd_command_t *wire);
bool sd_handle_command(sd_peer_t *host, uint8_t source, const sd_command_t *wire);
bool sd_receive(sd_peer_t *dest, uint8_t source, const sd_packet_t *packet);
void sd_publish(sd_peer_t *src, sd_packet_t *packet);
sd_pose_t sd_observe(const snap_link_t links[2], bool online);
