// main() of every class bot: scripts/build.sh compiles this file once per class with CAMPAIGN_BUILD set to its function.
#include "bot.h"
#include "builds.h"

int main() { return campaignMain(CAMPAIGN_BUILD()); }
