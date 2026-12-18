# SPDX-License-Identifier: GPL-3.0-or-later
# Darwin arm64 Swift -Onone assembly. Keep the compiler's line table and
# insert a call only at statements past the prologue of the primary file.
# Leave the 128-byte Darwin red zone untouched. The hook sees the actual
# register file and returns to the original instruction with flags intact.
$1 == ".cfi_startproc" { body = 0; stmt = 1 }
$1 == ".cfi_endproc" { body = 0 }
$1 == ".loc" {
    if (/prologue_end/) body = 1
    if (/is_stmt 1/) stmt = 1
    if (/is_stmt 0/) stmt = 0
    print
    if (body && stmt && $2 == 1 && $3 > 0 && $4 > 0) {
        print "\tstp x16, x30, [sp, #-144]!"
        print "\tbl _pd_hook"
        print "\tldp x16, x30, [sp], #144"
        sites++
    }
    next
}
{ print }
END { if (!sites) exit 1 }
