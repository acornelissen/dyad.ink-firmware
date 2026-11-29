"""Source package references must match the installed dependency version."""

import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch


spec = importlib.util.spec_from_file_location(
    "release_license", Path(__file__).resolve().parents[1] / "scripts/build_release_license.py"
)
release_license = importlib.util.module_from_spec(spec)
spec.loader.exec_module(release_license)


class SourceReferenceTest(unittest.TestCase):
    def test_registry_source_uses_installed_version(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)
            (path / ".piopm").write_text(json.dumps({
                "name": "Arduino-wolfSSL", "version": "5.7.2",
                "spec": {"owner": "wolfssl", "uri": None},
            }))
            self.assertEqual(
                release_license.source_reference(path),
                "https://dl.registry.platformio.org/download/wolfssl/library/"
                "Arduino-wolfSSL/5.7.2/Arduino-wolfSSL-5.7.2.tar.gz",
            )

    def test_framework_source_preserves_exact_archive_url(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary)
            source_url = "https://example.org/core-3.3.11.tar.xz"
            (path / ".piopm").write_text(json.dumps({"spec": {"uri": source_url}}))
            self.assertEqual(release_license.source_reference(path), source_url)

    def test_git_dependency_without_metadata_points_to_platformio_ini(self):
        with tempfile.TemporaryDirectory() as temporary:
            path = Path(temporary) / "AnimatedGIF"
            path.mkdir()
            self.assertEqual(
                release_license.source_reference(path),
                "See the AnimatedGIF URL and commit in platformio.ini.",
            )

    def test_missing_metadata_does_not_silently_omit_source(self):
        with tempfile.TemporaryDirectory() as temporary:
            with self.assertRaisesRegex(ValueError, "Missing source package metadata"):
                release_license.source_reference(Path(temporary))

    def test_sdk_mismatch_does_not_label_unrelated_sources_as_corresponding(self):
        with patch.object(release_license, "git", side_effect=["reader-sha", "pinned-sdk", "other-sdk"]):
            with self.assertRaisesRegex(ValueError, "SDK checkout differs"):
                release_license.build_license("default", "owner/reader", Path("packages"))


class HeaderTest(unittest.TestCase):
    def header(self, **overrides):
        arguments = dict(
            title=release_license.DEFAULT_TITLE, environment="default",
            source_url="https://example.org/reader", revision="reader-sha",
            sdk_url=release_license.DEFAULT_SDK_URL, sdk_revision="sdk-sha",
        )
        arguments.update(overrides)
        return release_license.release_header(**arguments)

    def test_defaults_keep_the_upstream_title_and_sdk_link(self):
        header = self.header()
        self.assertEqual(header.splitlines()[0], "CrossPoint Reader firmware licenses")
        self.assertIn("SDK source: https://github.com/Free-Ink/freeink-sdk/tree/sdk-sha\n", header)
        self.assertIn("Use the SDK revision and library source packages", header)

    def test_title_is_the_first_line(self):
        self.assertEqual(self.header(title="Example firmware licenses").splitlines()[0], "Example firmware licenses")

    def test_empty_sdk_url_leaves_out_the_sdk_line_and_revision_wording(self):
        header = self.header(sdk_url="")
        self.assertNotIn("SDK source", header)
        self.assertNotIn("sdk-sha", header)
        self.assertNotIn("SDK revision", header)
        self.assertIn("Use the library source packages listed in this file.", header)


if __name__ == "__main__":
    unittest.main()
