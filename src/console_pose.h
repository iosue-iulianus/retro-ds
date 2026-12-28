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
double console_wipe_at(int kind);
Con3DPose console_pose(int kind, double t);

/* Closing a game, the same backwards (the owner, Dec 27, 2026: "wipe back,
 * power off, remove cartridge or disc, spin the console and fade away"):
 * seconds since the band began to go back; how long until it's all gone. */
double console_close_len(int kind);
Con3DPose console_pose_close(int kind, double t);

#endif
