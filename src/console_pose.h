/* The start animation's motion (#267): where everything of a console is at a
 * moment, in seconds since the press. Only sums: con3d.c draws it, and
 * console_launch.c plays it. The places and times are the owner's approved
 * mockup's (Dec 27, 2026; the workspace's notes/consoles-267/play.html). */
#ifndef RETRODS_CONSOLE_POSE_H
#define RETRODS_CONSOLE_POSE_H

#include "con3d.h"

#include <stdbool.h>

/* when the console comes up out of the game's logo, and when the wipe may begin */
#define CONSOLE_IN 0.3
/* alone: the disc or cartridge without its console (#273; the approved
 * ui-mockups/disc-start-267/disc-start-mockup-2.mp4, spin.py) */
double console_wipe_at(int kind, bool alone);
Con3DPose console_pose(int kind, bool alone, double t);

/* Closing a game, the same backwards (the owner, Dec 27, 2026: "wipe back,
 * power off, remove cartridge or disc, spin the console and fade away"):
 * seconds since the band began to go back; how long until it's all gone.
 * Alone: a disc spins down; it faces the player, then is pulled off screen on an arc. */
double console_close_len(int kind, bool alone);
Con3DPose console_pose_close(int kind, bool alone, double t);

/* The console menu (#269, the owner's pick 1A): the console alone and lit, a
 * little right of the middle. turn: round, tilt: the camera higher (both
 * radians); zoom: 1 as the menu has it; aspect: the picture's width over its
 * height; much: 0 dark to 1. */
Con3DPose console_pose_menu(int kind, float turn, float tilt, float zoom, float aspect, float much);
/* how far a point of its front moves, in shares of the picture's height, for each radian it's turned */
float console_menu_reach(int kind, float zoom);

/* The VMU of VMU Manager (#207): turned and tipped by a finger (radians), standing at x, y
 * (shares of the picture from its middle, right and up), high: its height, a share of the picture's */
Con3DPose console_pose_vmu(float turn, float tilt, float x, float y, float high, float aspect, float much);

#endif
