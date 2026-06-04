#!/bin/sh
# Regenerate all dash codegen outputs into build/generated/
# Run from anywhere: sh build/regen.sh
# Requires: gcc, sh

set -e

SCRIPT=$(readlink -f "$0")
BUILDDIR=$(dirname "$SCRIPT")
SRCROOT=$(dirname "$BUILDDIR")
DASH="$SRCROOT/dash/src"
GEN="$SRCROOT/build/generated"
LINUX_CFG="$SRCROOT/build/linux"
TMPDIR="${TMPDIR:-/tmp}"

echo "==> Regenerating dash codegen outputs into $GEN"
mkdir -p "$GEN"

CC="${CC:-gcc}"
CFLAGS="-std=c99 -Wall -DBSD=1 -DSHELL -I$GEN -I$DASH -I$LINUX_CFG"

# --- token.h, token_vars.h (shell script) ---
echo "--> mktokens"
(cd "$GEN" && sh "$DASH/mktokens")

# --- syntax.c, syntax.h ---
echo "--> mksyntax"
$CC $CFLAGS -o "$TMPDIR/mksyntax" "$DASH/mksyntax.c"
(cd "$GEN" && "$TMPDIR/mksyntax")

# --- nodes.c, nodes.h ---
echo "--> mknodes"
$CC $CFLAGS -o "$TMPDIR/mknodes" "$DASH/mknodes.c"
(cd "$GEN" && "$TMPDIR/mknodes" "$DASH/nodetypes" "$DASH/nodes.c.pat")

# --- signames.c ---
echo "--> mksignames"
$CC $CFLAGS -o "$TMPDIR/mksignames" "$DASH/mksignames.c"
(cd "$GEN" && "$TMPDIR/mksignames")

# --- builtins.def, builtins.c, builtins.h ---
echo "--> mkbuiltins"
$CC -E -x c -I"$GEN" -I"$DASH" -I"$LINUX_CFG" -DBSD=1 -DSHELL \
    -include "$LINUX_CFG/config.h" \
    -o "$GEN/builtins.def" "$DASH/builtins.def.in"
(cd "$GEN" && sh "$DASH/mkbuiltins" "$GEN/builtins.def")

# --- init.c ---
# Scans dash .c files plus our src/input.c for INIT/RESET/FORKRESET blocks
echo "--> mkinit"
$CC $CFLAGS -o "$TMPDIR/mkinit" "$DASH/mkinit.c"
CFILES="$DASH/alias.c $DASH/arith_yacc.c $DASH/arith_yylex.c $DASH/cd.c \
$DASH/error.c $DASH/eval.c $DASH/exec.c $DASH/expand.c $DASH/histedit.c \
$DASH/jobs.c $DASH/mail.c $DASH/main.c $DASH/memalloc.c $DASH/miscbltin.c \
$DASH/mystring.c $DASH/options.c $DASH/output.c $DASH/parser.c $DASH/redir.c \
$DASH/show.c $DASH/system.c $DASH/trap.c $DASH/var.c \
$DASH/bltin/printf.c $DASH/bltin/test.c $DASH/bltin/times.c"
# Include our input.c if it exists (it has its own MKINIT blocks)
if [ -f "$SRCROOT/src/input.c" ]; then
    CFILES="$CFILES $SRCROOT/src/input.c"
else
    # Fall back to dash's input.c for the stdin_state INIT/RESET blocks
    CFILES="$CFILES $DASH/input.c"
fi
(cd "$GEN" && "$TMPDIR/mkinit" $CFILES)

echo "==> Done. Generated files in $GEN:"
ls "$GEN/"
