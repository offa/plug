import os

from conan import ConanFile
from conan.errors import ConanException
from conan.tools.cmake import CMakeToolchain
from conan.tools.files import copy


class Plug(ConanFile):
    settings = "os", "compiler", "build_type", "arch"
    generators = "CMakeDeps"

    # Qt and libusb are LGPL, hence they have to be linked dynamically
    default_options = {
        "libusb/*:shared": True,
        "qt/*:shared": True,
        "qt/*:opengl": "no",
        "qt/*:with_brotli": False,
        "qt/*:with_freetype": False,
        "qt/*:with_harfbuzz": False,
        "qt/*:with_icu": False,
        "qt/*:with_odbc": False,
        "qt/*:with_openal": False,
        "qt/*:openssl": False,
        "qt/*:with_pq": False,
        "qt/*:with_sqlite3": False,
    }

    def requirements(self):
        # Other platforms use the system packages
        if self.settings.os == "Windows":
            self.requires("libusb/1.0.30")
            self.requires("qt/6.12.1")

    def build_requirements(self):
        self.test_requires("gtest/1.18.0")

    def generate(self):
        licenses = os.path.join(self.generators_folder, "licenses")

        toolchain = CMakeToolchain(self)
        toolchain.variables["PLUG_LICENSES_DIR"] = licenses.replace("\\", "/")
        toolchain.generate()

        if self.settings.os != "Windows":
            return

        # Collect the licenses of everything that ends up in the package, incl. transitive dependencies.
        # Those are linked statically into Qt, hence they're not direct dependencies of plug and their
        # packages are only available with "-c tools.graph:skip_binaries=False"
        for dependency in self._shipped_dependencies(self):
            name = dependency.ref.name
            folder = dependency.package_folder
            if not folder or not copy(self, "*", os.path.join(folder, "licenses"), os.path.join(licenses, name)):
                raise ConanException(f"No license files found for {name}, is tools.graph:skip_binaries=False set?")

    def _shipped_dependencies(self, conanfile):
        for require, dependency in conanfile.dependencies.direct_host.items():
            if require.test or require.build:
                continue
            yield dependency
            yield from self._shipped_dependencies(dependency)
