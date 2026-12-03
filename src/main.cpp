// UTunes - entry point.
#include <whb/proc.h>

#include "app.h"
#include "util.h"

int main(int argc, char **argv)
{
   (void)argc;
   (void)argv;

   WHBProcInit();

   int status = 1;

   App *app = new App();
   if (app)
   {
      if (app->init())
         status = app->run();

      app->shutdown();
      delete app;
   }
   else
   {
      util::log("fatal: cannot allocate the application object");
   }

   WHBProcShutdown();
   return status;
}
