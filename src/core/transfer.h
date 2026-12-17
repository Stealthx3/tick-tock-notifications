// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

// Which way a file job goes: whether its files leave this computer (an
// upload, whose bead drains) or not (a download, whose bead fills). Which
// programs say enough for this is in docs/transfers.md.

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ticktock::notifications
{

enum class Place {
    Unknown, ///< no place, or one this does not know
    Here, ///< on this computer, its trash and its plugged-in disks included
    Away, ///< another computer or a phone
};

/// A mounted file system, as /proc/self/mountinfo has it.
struct Mount {
    std::string point;
    std::string type;
};

/// The mounts in the text of /proc/self/mountinfo. Reading that file never
/// waits for a server, as asking the file system about a path may.
std::vector<Mount> parseMountInfo(std::string_view text);

/// Where a path ("/…") or a URL is. A path on a network mount (a share, KIO's
/// own mount of a remote folder) is away.
Place placeOf(std::string_view url, const std::vector<Mount> &mounts = {});

/// The scheme of a URL in lower case, or "" for a path or anything else.
std::string schemeOf(std::string_view url);

/// What is known of a job.
struct Job {
    std::string app; ///< its desktop entry
    Place source = Place::Unknown;
    Place destination = Place::Unknown;
    bool oneField = false; ///< it describes itself by a file only, with no destination
};

/// True for an upload, false for a download, nothing while it cannot be told.
std::optional<bool> isUpload(const Job &job);

} // namespace ticktock::notifications
