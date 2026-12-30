import os

from conan import ConanFile
from conan.errors import ConanInvalidConfiguration
from conan.tools.files import copy, get

required_conan_version = ">=2.0"


class AndroidSdk(ConanFile):
    """The parts of the Android SDK that package and install an APK, downloaded from Google.

    The SDK's license does not allow redistributing it, so this recipe lives in the Walnut repository instead
    of ConanCenter: it downloads the SDK on the machine that uses it, once its user has accepted the license,
    and the package is never uploaded. Export it before building for Android:

        conan export recipes/android-sdk

    The package has the layout sdkmanager creates, so its folder works as ANDROID_HOME:
      build-tools/<version>   aapt2, d8, zipalign and apksigner
      platforms/android-<N>   android.jar of the platform the app is compiled against
      platform-tools          adb
    """

    name = "android-sdk"
    # The version of the build tools
    version = "35.0.0"
    description = "Android SDK build tools, platform and platform tools, downloaded from Google"
    license = "LicenseRef-Android-Software-Development-Kit-License"
    homepage = "https://developer.android.com/studio"
    url = "https://github.com/nisaldilshan/Walnut"
    package_type = "application"
    settings = "os", "arch"
    # The SDK may be downloaded for your own use but not redistributed
    upload_policy = "skip"
    build_policy = "missing"

    # API level of the platform
    _platform = "35"
    _platform_tools_version = "37.0.1"

    # Archive file names from Google's repository index, https://dl.google.com/android/repository/repository2-3.xml
    # (packages build-tools;35.0.0, platforms;android-35 and platform-tools 37.0.1), and their SHA-256 checksums. The
    # index only has SHA-1 checksums: check a new archive against those, then pin its SHA-256 here.
    _url = "https://dl.google.com/android/repository/"
    _build_tools = {
        "Linux": ("build-tools_r35_linux.zip", "bd3a4966912eb8b30ed0d00b0cda6b6543b949d5ffe00bea54c04c81e1561d88"),
        "Macos": ("build-tools_r35_macosx.zip", "530cdbd1ec315e1477624d7ed2f0f2962108d69f36eddba5894cef9ea2cedb48"),
        "Windows": ("build-tools_r35_windows.zip", "5753c679a1b90bcf6fbc9945a2ce39dfb9e74f1df0831a1e1866ae5b594326f0"),
    }
    _platform_tools = {
        "Linux": ("platform-tools_r37.0.1-linux.zip", "d230f13842f60f782a8645f9c813f8f845bf36089ea7289f28c48f17979313f1"),
        "Macos": ("platform-tools_r37.0.1-darwin.zip", "ee39ad5967e95c2a07f04dbcbde96b1a0c916ba376096db5d2f498b7727a5d1d"),
        "Windows": ("platform-tools_r37.0.1-win.zip", "45f4d63113e895ebde0c90f194099a4676b6ac653bd28d54314a9e022bbc1a99"),
    }
    _platform_archive = ("platform-35_r02.zip", "0988cacad01b38a18a47bac14a0695f246bc76c1b06c0eeb8eb0dc825ab0c8e0")

    @property
    def _build_tools_folder(self):
        return os.path.join("build-tools", self.version)

    @property
    def _platform_folder(self):
        return os.path.join("platforms", f"android-{self._platform}")

    def validate(self):
        if str(self.settings.os) not in self._build_tools:
            raise ConanInvalidConfiguration(f"Google publishes the Android SDK for Linux, macOS and Windows, not {self.settings.os}")
        if self.settings.os in ("Linux", "Windows") and self.settings.arch != "x86_64":
            raise ConanInvalidConfiguration(f"Google publishes the Android SDK build tools for {self.settings.os} on x86-64 only")

    def validate_build(self):
        # The same agreement sdkmanager asks to accept before it downloads anything
        if not self.conf.get("user.android-sdk:accept_license", default=False, check_type=bool):
            raise ConanInvalidConfiguration(
                "The Android SDK is downloaded from Google under the Android Software Development Kit License "
                "Agreement, https://developer.android.com/studio/terms. To accept it, pass "
                "-c:b user.android-sdk:accept_license=True")

    def _download(self, archive, folder):
        filename, sha256 = archive
        # Each archive has one top-level folder (e.g. android-15/ for build tools 35), which sdkmanager renames.
        get(self, self._url + filename, sha256=sha256, destination=os.path.join(self.build_folder, folder),
            strip_root=True, keep_permissions=True)

    def build(self):
        self._download(self._build_tools[str(self.settings.os)], self._build_tools_folder)
        self._download(self._platform_tools[str(self.settings.os)], "platform-tools")
        self._download(self._platform_archive, self._platform_folder)

    def package(self):
        for folder in ("build-tools", "platforms", "platform-tools"):
            copy(self, "*", src=os.path.join(self.build_folder, folder), dst=os.path.join(self.package_folder, folder))

    def package_info(self):
        self.cpp_info.includedirs = []
        self.cpp_info.libdirs = []
        # Puts adb and the build tools on the PATH of the build environment
        self.cpp_info.bindirs = ["platform-tools", self._build_tools_folder]
        self.buildenv_info.define_path("ANDROID_HOME", self.package_folder)
