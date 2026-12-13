/* Apply /data/orbis-env.txt to this process before glrun runs.
 *
 * SPDX-License-Identifier: MIT
 *
 * WHY THIS FILE EXISTS. Glrun's Mesa knobs are read with getenv() inside the
 * executable, and a PS4 title starts with no environment: there is no shell to
 * export ORBIS_ARENA_MIB=256 or MESA_LOG_LEVEL=info into. Every other consumer
 * of this driver has a frontend that parses /data/orbis-env.txt and calls
 * setenv() - orbis-compat documents the format and the reason
 * (src/orbis_env.cpp) - and this standalone probe has no frontend.
 *
 * HOW IT RUNS BEFORE GLrun. A constructor would be the natural place and does
 * not work here: this toolchain's `_init` is `xor %eax,%eax; ret`, so
 * .init_array entries are linked but never called (checked in the built ELF).
 * So glrun.c is compiled with -Dmain=glrun_main - no edit to the file, no copy
 * to drift - and this translation unit supplies the real entry point.
 *
 * WHAT THIS DOES NOT DO. It does not change Mesa, glrun.c, or the SDK. It adds
 * no knob of its own: every name it applies is one the driver already reads.
 *
 * The process keeps any value it already has (setenv overwrite = 0), which is
 * the order orbis-compat's orbis_env_get() documents.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* glrun.c, renamed by -Dmain=glrun_main. */
int glrun_main(void);

/* The same list, in the same order, that orbis-compat's src/orbis_env.cpp
 * loads: the generic file first, then the three names that packages already
 * on a console still read. A later file overrides an earlier one. */
static const char *const env_files[] = {
   "/data/orbis-env.txt",
   "/data/tempest-env.txt",
   "/data/retroarch-env.txt",
   "/data/glcore-env.txt",
};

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

static void
apply_file(const char *path)
{
   FILE *f = fopen(path, "r");
   if (f == NULL)
      return;

   char line[512];
   while (fgets(line, sizeof(line), f) != NULL) {
      char *key = trim_front(line);
      if (*key == '#' || *key == '\n' || *key == '\r' || *key == '\0')
         continue;

      char *eq = strchr(key, '=');
      if (eq == NULL)
         continue;
      *eq = '\0';

      char *val = trim_front(eq + 1);
      trim_back(key);
      trim_back(val);

      if (*key != '\0')
         setenv(key, val, 0);
   }

   fclose(f);
}

int
main(void)
{
   for (unsigned i = 0; i < sizeof(env_files) / sizeof(env_files[0]); i++)
      apply_file(env_files[i]);
   return glrun_main();
}
