/* A folder picker (issue #39; in Settings' design and on Android too since
 * #157): a page of its own listing the folders in one, until one is chosen
 * or it's left. The D-pad (or a tap) picks a folder and A opens it, B goes
 * up a folder, Use this folder chooses the one shown. Hidden folders aren't
 * listed. On Android, above a storage's top folder are the storages
 * themselves: Internal storage and each SD card (it reads them with All
 * files access; without it RetroDS uses Android's own picker). */
#ifndef RETRODS_FOLDERPICK_H
#define RETRODS_FOLDERPICK_H

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	FOLDER_CANCEL, /* left as it was */
	FOLDER_CHOSEN, /* out: the folder */
	FOLDER_AUTO,   /* "Automatic" (only offered with autoLabel) */
} FolderPick;

/* what the folder shown holds, said over the buttons ("5 RetroArch states here") */
typedef enum { FC_NONE, FC_STATES, FC_SNES, FC_PSX, FC_DC, FC_XBOX } FolderCount;

typedef struct {
	const char* title;     /* the page's heading */
	const char* start;     /* where it opens: the nearest folder of it that exists, else home */
	FolderCount count;
	const char* autoLabel; /* a button's text for the setting's automatic value, or NULL */
	bool needWrite;        /* RetroDS keeps files there: a folder it can't write in is refused */
	bool storages;         /* the storages above their top folders (Android) */
} FolderAsk;

FolderPick folder_pick(const FolderAsk* ask, char* out, size_t n);

#endif
