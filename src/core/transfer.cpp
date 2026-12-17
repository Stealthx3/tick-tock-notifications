// SPDX-FileCopyrightText: Tick-Tock contributors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "transfer.h"

#include <algorithm>
#include <array>
#include <cctype>

namespace ticktock::notifications
{

namespace
{

template<std::size_t N>
bool in(const std::array<std::string_view, N> &list, std::string_view s)
{
    return std::find(list.begin(), list.end(), s) != list.end();
}

// KIO's schemes for another computer or a phone. The host also asks KIO for
// one that is in neither list.
constexpr std::array<std::string_view, 20> kAway{"sftp",   "fish",  "ftp",  "ftps",  "smb",    "cifs",       "nfs",   "afp",    "mtp",     "kdeconnect",
                                                 "afc",    "dav",   "davs", "webdav", "webdavs", "http",      "https", "gdrive", "onedrive", "obexftp"};
constexpr std::array<std::string_view, 8> kHere{"file", "trash", "desktop", "recentlyused", "zip", "tar", "admin", "data"};
// Not every fuse mount: a Plasma Vault (fuse.gocryptfs, fuse.cryfs) is here.
constexpr std::array<std::string_view, 18> kAwayMounts{"nfs",           "nfs4",          "cifs",      "smb3",          "smbfs",       "9p",
                                                       "afs",           "ceph",          "davfs",     "fuse.davfs2",   "fuse.sshfs",  "fuse.kio-fuse",
                                                       "fuse.rclone",   "fuse.gvfsd-fuse", "fuse.curlftpfs", "fuse.jmtpfs", "fuse.simple-mtpfs", "fuse.s3fs"};

int hexOf(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

std::string percentDecoded(std::string_view s)
{
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size() && hexOf(s[i + 1]) >= 0 && hexOf(s[i + 2]) >= 0) {
            out += char(hexOf(s[i + 1]) * 16 + hexOf(s[i + 2]));
            i += 2;
        } else {
            out += s[i];
        }
    }
    return out;
}

bool isUnder(std::string_view path, std::string_view point)
{
    return point == "/" || (path.substr(0, point.size()) == point && (path.size() == point.size() || path[point.size()] == '/'));
}

Place placeOfPath(std::string_view path, const std::vector<Mount> &mounts)
{
    const Mount *best = nullptr;
    for (const Mount &m : mounts) {
        // The later of two on one point lies over the earlier.
        if (isUnder(path, m.point) && (!best || m.point.size() >= best->point.size())) {
            best = &m;
        }
    }
    return best && in(kAwayMounts, best->type) ? Place::Away : Place::Here;
}

} // namespace

std::vector<Mount> parseMountInfo(std::string_view text)
{
    std::vector<Mount> out;
    while (!text.empty()) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        // "36 35 98:0 /root /mount/point options … - type source options"
        std::vector<std::string_view> words;
        while (!line.empty()) {
            const std::size_t w = std::min(line.find(' '), line.size());
            words.push_back(line.substr(0, w));
            line.remove_prefix(std::min(w + 1, line.size()));
        }
        const auto dash = std::find(words.begin(), words.end(), "-");
        if (words.size() < 5 || dash == words.end() || dash + 1 == words.end()) {
            continue;
        }
        // Spaces and the like are written as \040.
        Mount m;
        const std::string_view p = words[4];
        for (std::size_t i = 0; i < p.size(); ++i) {
            if (p[i] == '\\' && i + 3 < p.size()) {
                m.point += char((p[i + 1] - '0') * 64 + (p[i + 2] - '0') * 8 + (p[i + 3] - '0'));
                i += 3;
            } else {
                m.point += p[i];
            }
        }
        m.type = *(dash + 1);
        out.push_back(std::move(m));
    }
    return out;
}

std::string schemeOf(std::string_view url)
{
    const std::size_t colon = url.find(':');
    if (colon == std::string_view::npos || colon < 2 || !std::isalpha(static_cast<unsigned char>(url[0]))) {
        return {};
    }
    std::string s;
    for (char c : url.substr(0, colon)) {
        const auto u = static_cast<unsigned char>(c);
        if (!std::isalnum(u) && c != '+' && c != '-' && c != '.') {
            return {};
        }
        s += char(std::tolower(u));
    }
    // "Note: a draft.txt" is a name, not a URL.
    return colon + 1 < url.size() && url[colon + 1] == '/' ? s : std::string();
}

Place placeOf(std::string_view url, const std::vector<Mount> &mounts)
{
    if (!url.empty() && url[0] == '/') {
        return placeOfPath(url, mounts);
    }
    const std::string scheme = schemeOf(url);
    if (scheme == "file") {
        std::string_view rest = url.substr(5);
        if (rest.substr(0, 2) == "//") {
            rest.remove_prefix(std::min(rest.find('/', 2), rest.size()));
        }
        return placeOfPath(percentDecoded(rest), mounts);
    }
    return in(kAway, scheme) ? Place::Away : in(kHere, scheme) ? Place::Here : Place::Unknown;
}

std::optional<bool> isUpload(const Job &job)
{
    // KDE Connect names no destination when it sends a file to a phone, only
    // the file; when it receives one it names the folder here.
    if (job.destination == Place::Unknown && job.oneField && std::string_view(job.app).substr(0, 18) == "org.kde.kdeconnect") {
        return true;
    }
    if (job.destination == Place::Here) {
        return false;
    }
    if (job.destination == Place::Unknown || job.source == Place::Unknown) {
        return std::nullopt;
    }
    return job.source == Place::Here;
}

} // namespace ticktock::notifications
