# Releasing

The owner releases; sessions prepare. Read this when an issue is a
release, or changes the updater or the release notes.

There is no release workflow: a release is made by hand. Nothing is
tagged, published or announced without the owner's word for that release.

**What the next release is, and what's in it,** is on the board (its Release
field).

## The steps

1. **The release commit** on the branch going into `retrods`: `VERSION`
   bumped and `CHANGELOG.md`'s Unreleased dated (only there, not before),
   then `scripts/pr-check.sh --full` on it, the heavy run: **the whole
   suite, always**, before a release (#94), whatever the branch touches,
   with the whole soaks, the theme check (#96) and the desktop Android
   build (#82); its Host: line in the pull request. The pull request merges into `retrods`, whose push
   runs CI.
2. **The APK** is that push's Android run (the release-signed build).
3. **Upload it twice** to a normal release (not a pre-release: GitHub's
   `releases/latest`, which the updater reads, skips those), once as each
   name. The `-update.apk` is a copy, so its checksum is the same:

   ```sh
   cp retrods-vX.Y.Z-android.apk retrods-vX.Y.Z-updater-android-update.apk
   gh release create vX.Y.Z -R iosue-iulianus/retro-ds --title vX.Y.Z \
     -F release-notes-vX.Y.Z.md retrods-vX.Y.Z-android.apk retrods-vX.Y.Z-updater-android-update.apk
   ```

   (or `gh release upload vX.Y.Z` with both files, for a release already
   made). **RetroDS Sync goes with it** (from 2.1, #175): the app for the VMU
   Pro, built from the release's commit and uploaded as
   `retrods-sync.vmupack`, the name the README and the notes give. The updater
   passes it over:

   ```sh
   APP=sync tools/vmupro-link/build.sh     # tools/vmupro-link/out/retrods-sync.vmupack
   sha256sum tools/vmupro-link/out/retrods-sync.vmupack     # for the notes
   gh release upload vX.Y.Z tools/vmupro-link/out/retrods-sync.vmupack -R iosue-iulianus/retro-ds
   ```

   Players download the plain APK from the Releases page; the in-app
   updater takes the `-update.apk` (from the version after 1.1.1), so
   GitHub's download counts tell new installs from updates (issue #35).
   Versions up to 1.1.1 take the plain one. The update file is named
   `-updater-android-update.apk`, not `-android-update.apk`, so GitHub's
   listing, by name, puts the plain APK first and the update file after it
   (issue #68: with the shorter name it sorted first and players downloaded
   it from the page). Check the listing after the release is made. v1.2.0's
   updater still takes it (it ends in `-android-update.apk`), and 1.1.1's
   ignores it (no `-android.apk` in the name). A release without the update
   file still updates (the updater falls back to the plain APK), but its
   counts mix again.
4. **The release notes** are kept outside the repository, one file a
   release: `../notes/release-notes/release-notes-vX.Y.Z.md`. The app's
   update screen shows them as What's new, up to the first `## Install`,
   `## Checksums` or `## Known` heading. It scrolls, but few will scroll far:
   keep that part short, in a player's words. **Nothing goes above the notes'
   first line, not even a comment:** the update screen shows it. **Each line
   stays under 600 bytes,** its links' addresses included: the updater cuts a
   longer one off there. Preview the notes on that screen before the release
   (`tools/update_mock.py --notes FILE`). The template:

   ```md
   - **...:** what's new, in a player's words.

   ## Install

   Download `retrods-vX.Y.Z-android.apk` below and open it on the handheld; it installs over the last version, keeping your saves and settings. New to RetroDS? See the [README](https://github.com/iosue-iulianus/retro-ds#readme).

   `retrods-vX.Y.Z-updater-android-update.apk` is the same file, for the app's own updater.

   ## Checksums

   SHA-256 of the APK (both files): `...`

   SHA-256 of `retrods-sync.vmupack`: `...`
   ```

## Things to know

- **`VERSION` is bumped only in the release commit,** and
  `CHANGELOG.md`'s Unreleased dated only there: so a build made
  before the release never carries the release's version.
- **A normal release, never a pre-release:** GitHub's `releases/latest`,
  which the updater reads, skips pre-releases.
- **A beta is the one exception** (#54: 2.0 goes out as
  `v2.0.0-beta.1` first): `VERSION` is `2.0.0-beta.1`, tagged
  `v2.0.0-beta.1` and made a GitHub pre-release (`gh release create ...
  --prerelease`), so the updater offers it to no one: testers install it by
  hand, from the Discord, and the next beta too (`-beta.2`; a release
  candidate is `-rc.1`). The release with the same numbers (`v2.0.0`) is
  newer than its betas, so **the testers reach it through the updater**
  (issue #159, `src/version.c`). Any other suffix is a test build
  (`1.2.0-ff6`, `2.0.0-dev`): it is never offered the release it was made
  from, only a higher one.
- **The same signing key for every release** (it is SNES DS's, kept on
  purpose): a build signed with another key can't install over the last
  one, and players would have to uninstall and lose their states.
- **Download counts** split new installs from updates only from the
  release after the one that added the update file (v1.2.0 on).
- **The updater checks** each time the game list opens and each time the
  app comes back to the front, at most every ten minutes (the owner, Dec
  7, 2026: a daily check missed a release made the same afternoon). Don't
  bring a daily limit back. A version put off with Later is offered once
  a run.
- **To test the updater end to end,** the Duo is put on the last public
  release and left to offer the new one itself. On the desktop:
  `RETRODS_UPDATE_ASSET=android` and `tools/update_mock.py --apk X
  --update-asset` (the suite's `app-update-test-build` and `updver`;
  `make test-version` for which version is offered which).
- **Say what's untested** in the notes: the AYN Thor is checked on the PC
  at its sizes only, unless a player with one has tried the build.
- **Finished outputs** (the APKs, clips, reels) are the owner's to
  publish; footage and media stay outside the repository.
