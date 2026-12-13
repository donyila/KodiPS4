/* Host-side driver for envfile.c. Not part of the PS4 build.
 *
 * envfile.c is compiled with -DENVFILE_HOST_TEST, -DENVFILE_PATH=<case file>
 * and -Dmain=envfile_main, and this file supplies the real main and a stand-in
 * glrun_main. test-envfile.sh runs the cases and checks the output.
 */
#include <stdio.h>
#include <stdlib.h>

int envfile_main(void);

int
glrun_main(void)
{
   printf("GLRUN_CALLED\n");
   return 7;
}

int
main(void)
{
   const int rc = envfile_main();
   const char *arena = getenv("ORBIS_ARENA_MIB");
   const char *level = getenv("MESA_LOG_LEVEL");

   printf("RET=%d ARENA=%s LOG=%s\n", rc,
          arena != NULL ? arena : "(unset)",
          level != NULL ? level : "(unset)");
   return 0;
}
