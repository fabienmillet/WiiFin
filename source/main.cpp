#include "core/App.h"
#include "core/Log.h"
#include <ogc/lwp.h>
#include <ogc/system.h>
#include <ogc/ios.h>

/* WiiFin can come up on another IOS (IOS61 on a Wii without IOS62, the
 * highest one up to 61). A USB LAN adapter patched into IOS58 only works there. */
static const int PREFERRED_IOS = 58;

int main(int argc, char* argv[]) {
    int startIos = IOS_GetVersion();
    if (startIos != PREFERRED_IOS) IOS_ReloadIOS(PREFERRED_IOS);
    Log::init();
    SYS_Report("[WiiFin] started on IOS%d, now IOS%d\n", startIos, (int)IOS_GetVersion());
    SYS_Report("[DBG] main thread self=%p\n", (void*)(uintptr_t)LWP_GetSelf());
    App app;
    app.init(argc > 0 ? argv[0] : nullptr);
    app.run();
    return 0;
}
