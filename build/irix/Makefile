# Makefile for ddsh - IRIX 6.5, MIPSpro 7.4.4
# Run from build/irix/: smake

SRCROOT = ../..
DASH    = $(SRCROOT)/dash/src
GEN     = $(SRCROOT)/build/generated
SRC     = $(SRCROOT)/src
JSMN    = $(SRCROOT)/jsmn
OUTDIR  = obj
PREFIX  = prefix.h

CC      = cc
CFLAGS  = -c99 -O2 -woff 1047,1110,1174,1209
CPPFLAGS = \
	-I. -I$(DASH) -I$(GEN) -I$(JSMN) -I$(SRC) \
	-DBSD=1 -DSHELL -DJOBS=1 -DDDSH=1 \
	-D_LARGEFILE64_SOURCE

TARGET  = ddsh

# Compile a dash or generated .c with prefix.h prepended.
# $1 = output .o, $2 = source .c
# A per-target temp name avoids collisions during parallel builds.
COMPILE_DASH = cat $(PREFIX) $2 > $1.tmp.c && \
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $1 $1.tmp.c ; \
	rc=$$? ; rm -f $1.tmp.c ; exit $$rc

# ---- object lists (no wildcards for smake) --------------------------------

DASH_OBJS = \
	$(OUTDIR)/d_alias.o \
	$(OUTDIR)/d_arith_yacc.o \
	$(OUTDIR)/d_arith_yylex.o \
	$(OUTDIR)/d_cd.o \
	$(OUTDIR)/d_error.o \
	$(OUTDIR)/d_eval.o \
	$(OUTDIR)/d_exec.o \
	$(OUTDIR)/d_expand.o \
	$(OUTDIR)/d_histedit.o \
	$(OUTDIR)/d_input.o \
	$(OUTDIR)/d_jobs.o \
	$(OUTDIR)/d_mail.o \
	$(OUTDIR)/d_main.o \
	$(OUTDIR)/d_memalloc.o \
	$(OUTDIR)/d_miscbltin.o \
	$(OUTDIR)/d_mystring.o \
	$(OUTDIR)/d_options.o \
	$(OUTDIR)/d_output.o \
	$(OUTDIR)/d_parser.o \
	$(OUTDIR)/d_redir.o \
	$(OUTDIR)/d_show.o \
	$(OUTDIR)/d_system.o \
	$(OUTDIR)/d_trap.o \
	$(OUTDIR)/d_var.o \
	$(OUTDIR)/d_printf.o \
	$(OUTDIR)/d_test.o \
	$(OUTDIR)/d_times.o

GEN_OBJS = \
	$(OUTDIR)/g_builtins.o \
	$(OUTDIR)/g_init.o \
	$(OUTDIR)/g_nodes.o \
	$(OUTDIR)/g_signames.o \
	$(OUTDIR)/g_syntax.o

DDSH_OBJS = \
	$(OUTDIR)/x_str.o \
	$(OUTDIR)/x_debug.o \
	$(OUTDIR)/x_ddsh_input.o \
	$(OUTDIR)/x_router.o \
	$(OUTDIR)/x_meta.o \
	$(OUTDIR)/x_http.o \
	$(OUTDIR)/x_llm.o \
	$(OUTDIR)/x_context.o \
	$(OUTDIR)/x_tools.o \
	$(OUTDIR)/x_capture.o \
	$(OUTDIR)/x_ddsh.o

ALL_OBJS = $(DASH_OBJS) $(GEN_OBJS) $(DDSH_OBJS)

# ---- targets ----------------------------------------------------------------

all: $(OUTDIR) $(TARGET)

$(OUTDIR):
	mkdir -p $(OUTDIR)

$(TARGET): $(ALL_OBJS)
	$(CC) -o $@ $(ALL_OBJS)

clean:
	rm -rf $(OUTDIR) $(TARGET)

# ---- dash sources (prefix.h prepended via cat) ------------------------------

$(OUTDIR)/d_alias.o: $(DASH)/alias.c $(PREFIX)
	cat $(PREFIX) $(DASH)/alias.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_arith_yacc.o: $(DASH)/arith_yacc.c $(PREFIX)
	cat $(PREFIX) $(DASH)/arith_yacc.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_arith_yylex.o: $(DASH)/arith_yylex.c $(PREFIX)
	cat $(PREFIX) $(DASH)/arith_yylex.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_cd.o: $(DASH)/cd.c $(PREFIX)
	cat $(PREFIX) $(DASH)/cd.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_error.o: $(DASH)/error.c $(PREFIX)
	cat $(PREFIX) $(DASH)/error.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_eval.o: $(DASH)/eval.c $(PREFIX)
	cat $(PREFIX) $(DASH)/eval.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_exec.o: $(DASH)/exec.c $(PREFIX)
	cat $(PREFIX) $(DASH)/exec.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_expand.o: $(DASH)/expand.c $(PREFIX)
	cat $(PREFIX) $(DASH)/expand.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_histedit.o: $(DASH)/histedit.c $(PREFIX)
	cat $(PREFIX) $(DASH)/histedit.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_input.o: $(DASH)/input.c $(PREFIX)
	cat $(PREFIX) $(DASH)/input.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_jobs.o: $(DASH)/jobs.c $(PREFIX)
	cat $(PREFIX) $(DASH)/jobs.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_mail.o: $(DASH)/mail.c $(PREFIX)
	cat $(PREFIX) $(DASH)/mail.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_main.o: $(DASH)/main.c $(PREFIX)
	cat $(PREFIX) $(DASH)/main.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_memalloc.o: $(DASH)/memalloc.c $(PREFIX)
	cat $(PREFIX) $(DASH)/memalloc.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_miscbltin.o: $(DASH)/miscbltin.c $(PREFIX)
	cat $(PREFIX) $(DASH)/miscbltin.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_mystring.o: $(DASH)/mystring.c $(PREFIX)
	cat $(PREFIX) $(DASH)/mystring.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_options.o: $(DASH)/options.c $(PREFIX)
	cat $(PREFIX) $(DASH)/options.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_output.o: $(DASH)/output.c $(PREFIX)
	cat $(PREFIX) $(DASH)/output.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_parser.o: $(DASH)/parser.c $(PREFIX)
	cat $(PREFIX) $(DASH)/parser.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_redir.o: $(DASH)/redir.c $(PREFIX)
	cat $(PREFIX) $(DASH)/redir.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_show.o: $(DASH)/show.c $(PREFIX)
	cat $(PREFIX) $(DASH)/show.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_system.o: $(DASH)/system.c $(PREFIX)
	cat $(PREFIX) $(DASH)/system.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_trap.o: $(DASH)/trap.c $(PREFIX)
	cat $(PREFIX) $(DASH)/trap.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_var.o: $(DASH)/var.c $(PREFIX)
	cat $(PREFIX) $(DASH)/var.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_printf.o: $(DASH)/bltin/printf.c $(PREFIX)
	cat $(PREFIX) $(DASH)/bltin/printf.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -I$(DASH)/bltin -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_test.o: $(DASH)/bltin/test.c $(PREFIX)
	cat $(PREFIX) $(DASH)/bltin/test.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -I$(DASH)/bltin -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/d_times.o: $(DASH)/bltin/times.c $(PREFIX)
	cat $(PREFIX) $(DASH)/bltin/times.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -I$(DASH)/bltin -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

# ---- generated sources (prefix.h prepended via cat) ------------------------

$(OUTDIR)/g_builtins.o: $(GEN)/builtins.c $(PREFIX)
	cat $(PREFIX) $(GEN)/builtins.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/g_init.o: $(GEN)/init.c $(PREFIX)
	cat $(PREFIX) $(GEN)/init.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/g_nodes.o: $(GEN)/nodes.c $(PREFIX)
	cat $(PREFIX) $(GEN)/nodes.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/g_signames.o: $(GEN)/signames.c $(PREFIX)
	cat $(PREFIX) $(GEN)/signames.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

$(OUTDIR)/g_syntax.o: $(GEN)/syntax.c $(PREFIX)
	cat $(PREFIX) $(GEN)/syntax.c > $@.tmp.c && $(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $@.tmp.c ; rc=$$? ; rm -f $@.tmp.c ; exit $$rc

# ---- ddsh sources (already include compat.h; just need config.h defines) ---

$(OUTDIR)/x_str.o: $(SRC)/str.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/str.c

$(OUTDIR)/x_debug.o: $(SRC)/debug.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/debug.c

$(OUTDIR)/x_ddsh_input.o: $(SRC)/ddsh_input.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/ddsh_input.c

$(OUTDIR)/x_router.o: $(SRC)/router.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/router.c

$(OUTDIR)/x_meta.o: $(SRC)/meta.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/meta.c

$(OUTDIR)/x_http.o: $(SRC)/http.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/http.c

$(OUTDIR)/x_llm.o: $(SRC)/llm.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/llm.c

$(OUTDIR)/x_context.o: $(SRC)/context.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/context.c

$(OUTDIR)/x_tools.o: $(SRC)/tools.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/tools.c

$(OUTDIR)/x_capture.o: $(SRC)/capture.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/capture.c

$(OUTDIR)/x_ddsh.o: $(SRC)/ddsh.c
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $(SRC)/ddsh.c
