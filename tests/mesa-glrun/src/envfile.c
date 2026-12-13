/* Apply /data/orbis-env.txt to this process, or refuse to start.
 *
 * SPDX-License-Identifier: MIT
 *
 * WHY THIS FILE EXISTS. Glrun's Mesa knobs are read with getenv() inside the
 * executable, and a PS4 title starts with no environment: there is no shell to
 * export ORBIS_ARENA_MIB=256 into. Every other consumer of this driver has a
 * frontend that parses /data/orbis-env.txt and calls setenv() - orbis-compat
 * documents the format and the reason (src/orbis_env.cpp) - and this
 * standalone probe has no frontend.
 *
 * WHY IT IS FAIL-CLOSED. Without ORBIS_ARENA_MIB the driver starts its
 * 1024/512/256/128 MiB ladder. The first rung is the size that has frozen a
 * console before, and this is the first run of a new GPU stack on 6.72. So a
 * missing file, an unreadable file, a malformed line, a failed setenv(), or an
 * ORBIS_ARENA_MIB that is not exactly "256" ends the process before
 * glrun_main(), which means before EGL, RADV or any direct-memory allocation.
 *
 * HOW IT RUNS BEFORE GLrun. A constructor would be the natural place and does
 * not work here: this toolchain's _init is `xor %eax,%eax; ret`, so .init_array
 * entries are linked but never called (checked in the built ELF). So glrun.c is
 * compiled with -Dmain=glrun_main - no edit to the file - and this translation
 * unit supplies the real entry point.
 *
 * PRECEDENCE. Exactly one file is read. Every value in it is applied with
 * setenv(..., 1), so the file wins over anything the process already had, and
 * then getenv() is used to confirm what the process really holds. This is a
 * deliberate change from the earlier version, which used overwrite = 0 and read
 * four files: overwrite = 0 means the FIRST writer wins, so "a later file
 * overrides an earlier one" was never true. With one file there is no
 * cross-file question left.
 *
 * WHAT THIS DOES NOT DO. It does not change Mesa, glrun.c, the SDK or the
 * package. It adds no knob: every name it applies is one the driver reads.
 *
 * DIAGNOSTICS. Every message goes to klog through sceKernelDebugOutText(0, ...),
 * which is the channel orbis-compat's optional/ps4_app.cpp uses before netlog
 * exists (and the import this ELF already needs). No new import is introduced.
 */
#define _POSIX_C_SOURCE 200809L /* setenv() on the host test build */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ENVFILE_PATH
#define ENVFILE_PATH "/data/orbis-env.txt"
#endif

/* The only arena size this probe accepts. */
#define ENVFILE_ARENA_KEY "ORBIS_ARENA_MIB"
#define ENVFILE_ARENA_VAL "256"

#ifndef ENVFILE_HOST_TEST
#include <orbis/libkernel.h>
#endif

/* glrun.c, renamed by -Dmain=glrun_main. */
int glrun_main(void);

static void
diag(const char *msg)
{
#ifdef ENVFILE_HOST_TEST
   fprintf(stderr, "%s\n", msg);
#else
   sceKernelDebugOutText(0, "%s", msg);
#endif
}

static char *
trim_front(char *s)
{
   while (*s == ' ' || *s == '\t')
      s++;
   return s;
}

static void
trim_back(char *s)
{
   char *end = s + strlen(s);
   while (end > s) {
      const char c = end[-1];
      if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
         break;
      *--end = '\0';
   }
}

static int
fail(const char *what, const char *detail)
{
   char msg[704];
   snprintf(msg, sizeof(msg),
            "glrun-env: FAIL %s: %s - refusing to start, Mesa was not initialized",
            what, detail);
   diag(msg);
   return 1;
}

/* Returns 0 only when the file was read whole, every line parsed, every value
 * applied, and ORBIS_ARENA_MIB was present and exactly "256". */
static int
apply_file(const char *path)
{
   FILE *f = fopen(path, "r");
   if (f == NULL)
      return fail("cannot open", path);

   char line[512];
   int saw_arena = 0;
   unsigned lineno = 0;

   while (fgets(line, sizeof(line), f) != NULL) {
      lineno++;

      /* A line with no newline that is not the last line was cut by the
       * buffer. Refuse rather than apply a truncated value. */
      if (strchr(line, '\n') == NULL && !feof(f)) {
         fclose(f);
         return fail("line too long", path);
      }

      char *key = trim_front(line);
      if (*key == '#' || *key == '\n' || *key == '\r' || *key == '\0')
         continue;

      char *eq = strchr(key, '=');
      if (eq == NULL) {
         fclose(f);
         return fail("malformed line (no '=')", path);
      }
      *eq = '\0';

      char *val = trim_front(eq + 1);
      trim_back(key);
      trim_back(val);

      if (*key == '\0') {
         fclose(f);
         return fail("malformed line (empty key)", path);
      }

      /* Validate before setenv(): a wrong arena size must never enter the
       * environment, not even for the moment before it is checked. */
      if (strcmp(key, ENVFILE_ARENA_KEY) == 0) {
         if (strcmp(val, ENVFILE_ARENA_VAL) != 0) {
            fclose(f);
            return fail(ENVFILE_ARENA_KEY " is not " ENVFILE_ARENA_VAL,
                        val[0] != '\0' ? val : "(empty)");
         }
         saw_arena = 1;
      }

      if (setenv(key, val, 1) != 0) {
         fclose(f);
         return fail("setenv() failed for", key);
      }

      const char *got = getenv(key);
      if (got == NULL || strcmp(got, val) != 0) {
         fclose(f);
         return fail("getenv() does not read back", key);
      }
   }

   if (ferror(f)) {
      fclose(f);
      return fail("read error on", path);
   }
   fclose(f);

   if (!saw_arena)
      return fail(ENVFILE_ARENA_KEY " is missing from", path);

   return 0;
}

int
main(void)
{
   if (apply_file(ENVFILE_PATH) != 0)
      return 1;

   /* Requirement, checked after the file was closed: the process really
    * holds 256, so the driver's ladder is skipped. */
   const char *arena = getenv(ENVFILE_ARENA_KEY);
   if (arena == NULL || strcmp(arena, ENVFILE_ARENA_VAL) != 0)
      return fail("final " ENVFILE_ARENA_KEY " is not " ENVFILE_ARENA_VAL,
                  arena != NULL ? arena : "(unset)");

   char msg[704];
   snprintf(msg, sizeof(msg),
            "glrun-env: OK %s loaded, " ENVFILE_ARENA_KEY "=" ENVFILE_ARENA_VAL
            " verified - entering glrun_main", ENVFILE_PATH);
   diag(msg);

   return glrun_main();
}
