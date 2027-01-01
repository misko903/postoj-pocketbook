#include <inkview.h>

#include "app.h"

namespace {
pj::Ui* ui = nullptr;
int handler(int type, int par1, int par2) {
    if (!ui) ui = new pj::Ui();
    return ui->onEvent(type, par1, par2);
}
}  // namespace

int main() {
    pj::appLog("main %s", PJ_VERSION);  // a missing log line means the program never started
    InkViewMain(handler);
    return 0;
}
