# SPDX-FileCopyrightText: Tick-Tock contributors
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Reads the host's "moved:" lines (debug logging): one line a move, the frames
# it drew, each as <ms>,<animation ms>:<x>,<y>: the time since it heard of the
# move, by the wall clock and by the one Qt's animations go by, and the first
# bead's center. The first is where it stood, not yet a frame.
#   -v want=frame            the time between frames that moved, in ms (wall clock)
#   -v want=curve -v ms=420 -v to=742
#                            the last move, to that x, against OutQuad and
#                            InOutCubic of that length: frames, then the mean
#                            distance from each (0 to 1 of the way)
# The curve goes by the animations' clock, which on a busy machine steps by
# frames drawn and not by time passed. The move may start a frame before or
# after that clock does; the best start in there counts for each curve. So a
# slow machine moves no frame off its curve: only its shape and length count.
function abs(v) { return v < 0 ? -v : v }
function quad(u) { return 1 - (1 - u) ^ 2 }
function cubic(u) { return u < 0.5 ? 4 * u ^ 3 : 1 - (2 - 2 * u) ^ 3 / 2 }
function median(a, n,  i, j, v) {
    for (i = 2; i <= n; i++) { v = a[i]; for (j = i - 1; j > 0 && a[j] > v; j--) a[j + 1] = a[j]; a[j + 1] = v }
    return n ? a[int((n + 1) / 2)] : 0
}
function distance(curve, from,  i, u, sum) {
    for (i = 1; i <= n; i++) {
        u = (t[i] - from) / ms; u = u < 0 ? 0 : u > 1 ? 1 : u
        sum += abs(way[i] - (curve == "quad" ? quad(u) : cubic(u)))
    }
    return sum / n
}
function best(curve,  from, d, b) {
    b = 1
    for (from = -step; from <= first + step; from++) { d = distance(curve, from); if (d < b) b = d }
    return b
}
/ moved: / {
    sub(/.* moved: /, ""); frames = split($0, f, " ")
    for (i = 1; i <= frames; i++) {
        split(f[i], p, /[:,]/); wall[i] = p[1]; time[i] = p[2]; x[i] = p[3]
        if (i > 2 && x[i] != x[i - 1]) { gaps[++g] = time[i] - time[i - 1]; shown += wall[i] - wall[i - 1] }
    }
}
END {
    if (want == "frame") { printf "%d\n", g ? shown / g : 0; exit }
    step = median(gaps, g)
    if (frames < 2 || x[1] == to) { print "0 1 1"; exit }
    first = time[2]
    # The frames on the way: up to the first one at its end.
    for (i = 2; i <= frames; i++) {
        n++; t[n] = time[i]; way[n] = (x[i] - x[1]) / (to - x[1])
        if (x[i] == to) break
    }
    printf "%d %.3f %.3f\n", n, best("quad"), best("cubic")
}
