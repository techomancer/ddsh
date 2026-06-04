# ddsh Linux build — GNU make, GCC/clang
# Run from build/linux/: make [-j4]

SRCROOT = ../..
DASH    = $(SRCROOT)/dash/src
GEN     = $(SRCROOT)/build/generated
SRC     = $(SRCROOT)/src
JSMN    = $(SRCROOT)/jsmn
OUTDIR  = obj

CC      = cc
CFLAGS  = -std=c99 -O2 -Wall -Wextra -Wno-unused-parameter
CPPFLAGS = \
	-I. -I$(DASH) -I$(GEN) -I$(JSMN) -I$(SRC) \
	-DBSD=1 -DSHELL -DJOBS=1 -DDDSH=1 \
	-include $(SRC)/compat.h \
	-include config.h

TARGET = ddsh

# All objects live flat in $(OUTDIR)/ to avoid subdir issues.
# Prefix: d_ = dash, g_ = generated, x_ = ddsh

D = $(OUTDIR)/d_
G = $(OUTDIR)/g_
X = $(OUTDIR)/x_

DASH_OBJS = \
	$(D)alias.o $(D)arith_yacc.o $(D)arith_yylex.o $(D)cd.o \
	$(D)error.o $(D)eval.o $(D)exec.o $(D)expand.o $(D)histedit.o \
	$(D)input.o $(D)jobs.o $(D)mail.o $(D)main.o $(D)memalloc.o \
	$(D)miscbltin.o $(D)mystring.o $(D)options.o $(D)output.o \
	$(D)parser.o $(D)redir.o $(D)show.o $(D)system.o $(D)trap.o \
	$(D)var.o $(D)printf.o $(D)test.o $(D)times.o

GEN_OBJS = \
	$(G)builtins.o $(G)init.o $(G)nodes.o $(G)signames.o $(G)syntax.o

DDSH_OBJS = \
	$(X)str.o $(X)debug.o $(X)ddsh_input.o $(X)router.o $(X)meta.o \
	$(X)http.o $(X)llm.o $(X)context.o $(X)tools.o $(X)capture.o $(X)ddsh.o

ALL_OBJS = $(DASH_OBJS) $(GEN_OBJS) $(DDSH_OBJS)

.PHONY: all clean regen

all: $(TARGET)

$(OUTDIR):
	mkdir -p $(OUTDIR)

$(TARGET): $(ALL_OBJS)
	$(CC) $(CFLAGS) -o $@ $^

# --- dash rules ---
$(D)%.o: $(DASH)/%.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

# bltin/ sources (compiled with same flags, flat obj name)
$(D)printf.o: $(DASH)/bltin/printf.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

$(D)test.o: $(DASH)/bltin/test.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

$(D)times.o: $(DASH)/bltin/times.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

# --- generated rules ---
$(G)%.o: $(GEN)/%.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

# --- ddsh rules ---
$(X)%.o: $(SRC)/%.c | $(OUTDIR)
	$(CC) $(CFLAGS) $(CPPFLAGS) -c -o $@ $<

regen:
	sh $(SRCROOT)/build/regen.sh

clean:
	rm -rf $(OUTDIR) $(TARGET)
