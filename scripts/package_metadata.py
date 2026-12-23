# SPDX-License-Identifier: Apache-2.0
"""Use the CMake project version for every native delivery artifact."""
import pathlib
import re

ROOT = pathlib.Path(__file__).resolve().parent.parent


def project_version():
    match = re.search(r'project\(GenesJukebox\s+VERSION\s+(\d+\.\d+\.\d+)\s',
                      (ROOT / 'CMakeLists.txt').read_text())
    if not match:
        raise RuntimeError('CMake must declare a three-part GenesJukebox version.')
    return match.group(1)


def require_current_build():
    version = project_version()
    cache = (ROOT / 'build/CMakeCache.txt').read_text()
    if not re.search(r'^CMAKE_PROJECT_VERSION:STATIC=' + re.escape(version) + r'$', cache, re.M):
        raise RuntimeError('Build version is stale. Run ./scripts/build.sh first.')
    return version


def package_stem(system, architecture):
    return f'GenesJukebox-{project_version()}-{system.lower()}-{architecture}-personal'
