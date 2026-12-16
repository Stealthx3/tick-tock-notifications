<!--
SPDX-FileCopyrightText: Tick-Tock contributors
SPDX-License-Identifier: GPL-2.0-or-later
-->

# Uploads and downloads: who says which way a file goes

A transfer's bead is glass with water in the app's color. A download fills it; an upload starts full and drains, with the wave running the other way. Its percentage counts up in both. An upload is a job whose source is on this computer and whose destination is not. A job that does not say enough is a download.

Read from the sources on 2026-12-16 (current development branches of plasma-workspace, kjobwidgets, KIO, kio-extras, KDE Connect, Ark and Plasma Browser Integration).

## What reaches the notification server

libnotificationmanager's `Job` has the destination (`destUrl`) but **no source**. Its description has two fields of label and value. KIO's copy and move jobs always give the source first and the destination second. The labels are translated, so the source is told by its position, never by its label.

| Program | Destination | Source | Told? |
|---|---|---|---|
| Dolphin and every other program that copies or moves with KIO (`CopyJob`, `FileCopyJob`) | `destUrl`, from the start | first field: a path, or a URL when remote | **yes, both ways** |
| KDE Connect, sending a file to a phone | none | one field, the file's name | **yes:** it names a destination when it receives and none when it sends. This is an inference from its code |
| KDE Connect, receiving | the folder here | the phone's name | yes, a download |
| A browser **with** Plasma's browser extension | the folder here | the file's address | yes, a download. The extension reports no uploads |
| A browser without the extension | no job at all | | no bead with water |
| Ark, extracting | the folder here | the archive | yes, a download as today |
| Ark, making an archive | the archive, when it is added from a file manager | not checked | a download as today |
| KIO jobs with no destination (delete, empty the trash, a lone `TransferJob`) | none | at most one field | no: a download as today |

Not checked: Spectacle, KGet, Discover and Purpose's other share targets.

## What counts as away (`src/core/transfer.cpp`)

- The network and phone schemes: sftp, fish, ftp, smb, nfs, mtp, kdeconnect, afc, webdav, gdrive and the like. KIO's own class of a scheme is not enough: mtp and kdeconnect have none. It is asked only for a scheme the list lacks.
- A path on a network mount: NFS, SMB, sshfs, rclone and KIO's own mounts (`/run/user/…/kio-fuse-…`). The mounts come from `/proc/self/mountinfo`, which never waits for a server. Other FUSE mounts are here, so a Plasma Vault is no upload.
- The trash, archives and plugged-in disks are here. From one remote place to another is a download.

The source may be said a moment after the job begins. Until then the bead is an empty download.
