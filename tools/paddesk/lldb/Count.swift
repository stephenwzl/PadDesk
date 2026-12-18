// SPDX-License-Identifier: GPL-3.0-or-later
func increment(_ value: Int) -> Int {
    let result = value + 1
    print("counter =", result)
    return result
}
var count = 0
for _ in 1...2 {
    count = increment(count)
}
