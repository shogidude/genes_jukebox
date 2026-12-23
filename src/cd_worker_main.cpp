// SPDX-License-Identifier: Apache-2.0
#include "cdrip.h"
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  auto backend = gene::nativeCdBackend();
  return gene::cdWorkerMain(*backend);
}
