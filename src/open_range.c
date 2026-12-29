/* Opens the PS5's built-in web browser on the shooting range (after the SDK's browser sample). */
#include <stdio.h>

int sceUserServiceInitialize(void *);
int sceUserServiceTerminate(void);
int sceSystemServiceLaunchWebBrowser(const char *uri, void *);

int main(void)
{
    sceUserServiceInitialize(NULL);
    int rc = sceSystemServiceLaunchWebBrowser(RANGE_URL, NULL);
    printf("ps5-wii-lightgun: open %s -> 0x%x\n", RANGE_URL, rc);
    sceUserServiceTerminate();
    return rc != 0;
}
