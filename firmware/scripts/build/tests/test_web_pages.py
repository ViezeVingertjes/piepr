"""Tests for web_pages.py. Run: python3 -m unittest discover -s firmware/scripts/build"""
import gzip
import json
import pathlib
import re
import shutil
import subprocess
import tempfile
import unittest

import web_pages

WEB = pathlib.Path(__file__).parents[3] / "web"


def site(pages, dutch, shared=None, layout="[[+main]]"):
    """A temporary web/ folder with these pages (a text without sections is its
    main), translations, files under shared/ and layout."""
    folder = tempfile.TemporaryDirectory()
    files = {"lang/nl.json": json.dumps(dutch), "shared/layout.html": layout}
    files.update({"shared/" + path: text for path, text in (shared or {}).items()})
    for name, text in pages.items():
        files["pages/%s/%s.html" % (name, name)] = text if "[[#" in text else "[[#main]]\n" + text
    for path, text in files.items():
        file = pathlib.Path(folder.name) / path
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_text(text, encoding="utf-8")
    return folder


def html(pages, name, language):
    return gzip.decompress(pages[name][language]).decode("utf-8")


class WebPages(unittest.TestCase):
    def build(self, pages, dutch, values=None, **more):
        with site(pages, dutch, **more) as folder:
            return web_pages.build(folder, values)

    def test_a_page_is_the_folder_that_holds_it(self):
        pages = self.build({"a": "<p>x</p>", "b": "<p>y</p>"}, {})
        self.assertEqual(sorted(pages), ["a", "b"])
        self.assertEqual(sorted(pages["a"]), ["en", "nl"])

    def test_english_keeps_the_text_and_dutch_gets_the_translation(self):
        pages = self.build({"a": "<p>[[Save]]</p>"}, {"Save": "Opslaan"})
        self.assertEqual(html(pages, "a", "en"), "<p>Save</p>")
        self.assertEqual(html(pages, "a", "nl"), "<p>Opslaan</p>")

    def test_indentation_and_blank_lines_are_dropped(self):
        pages = self.build({"a": "<main>\n\n   <p>x</p>\n</main>\n"}, {})
        self.assertEqual(html(pages, "a", "en"), "<main>\n<p>x</p>\n</main>")

    def test_each_page_knows_its_own_and_the_other_language(self):
        pages = self.build({"a": '<html lang="[[@lang]]"><b>[[@lang-name]]</b><a href="/?lang=[[@other]]">[[@other-name]]</a>'}, {})
        self.assertEqual(html(pages, "a", "en"), '<html lang="en"><b>English</b><a href="/?lang=nl">Nederlands</a>')
        self.assertEqual(html(pages, "a", "nl"), '<html lang="nl"><b>Nederlands</b><a href="/?lang=en">English</a>')

    def test_the_layout_places_the_sections(self):
        pages = self.build({"a": "[[#title]]\n[[Saved]]\n[[#header]]\n<h1>H</h1>\n[[#main]]\n<p>M</p>\n"}, {"Saved": "Opgeslagen"},
                           layout="<title>[[+title]]</title>\n<header>\n[[+header]]\n</header>\n<main>[[+main]]</main>\n")
        self.assertEqual(html(pages, "a", "nl"), "<title>Opgeslagen</title>\n<header>\n<h1>H</h1>\n</header>\n<main><p>M</p></main>")

    def test_a_layout_line_for_a_section_the_page_leaves_out_is_dropped(self):
        layout = "[[+main]]\n<script>(function () { [[+js]] })();</script>\n"
        pages = self.build({"a": "<p>x</p>", "b": "[[#main]]\n<p>y</p>\n[[#js]]\nvar a = 1;\n"}, {}, layout=layout)
        self.assertEqual(html(pages, "a", "en"), "<p>x</p>")
        self.assertEqual(html(pages, "b", "en"), "<p>y</p>\n<script>(function(){var a=1;})();</script>")

    def test_a_section_the_layout_has_no_place_for_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, r"pages/a/a.html.*\[\[#footer\]\]"):
            self.build({"a": "[[#main]]\n<p>x</p>\n[[#footer]]\n<p>y</p>\n"}, {})

    def test_text_before_the_first_section_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html.*before the first section"):
            self.build({"a": "<p>stray</p>\n[[#main]]\n<p>x</p>\n"}, {})

    def test_a_page_without_main_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, r"pages/a/a.html.*\[\[#main\]\]"):
            self.build({"a": "[[#title]]\nT\n"}, {}, layout="<title>[[+title]]</title>\n[[+main]]\n")

    def test_a_section_written_twice_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, r"pages/a/a.html.*\[\[#main\]\] twice"):
            self.build({"a": "[[#main]]\n<p>x</p>\n[[#main]]\n<p>y</p>\n"}, {})

    def test_a_stray_file_between_the_pages_is_no_page(self):
        with site({"a": "<p>x</p>"}, {}) as folder:
            (pathlib.Path(folder) / "pages" / ".DS_Store").write_text("x", encoding="utf-8")
            self.assertEqual(sorted(web_pages.build(folder)), ["a"])

    def test_a_file_from_outside_web_cannot_be_put_in(self):
        with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html"):
            self.build({"a": "[[>shared/../../secret.txt]]"}, {})

    def test_a_name_in_capitals_nobody_gave_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, r"pages/a/a.html.*\{TCP_PRT\}"):
            self.build({"a": "<p>[[Port {TCP_PRT}.]]</p>"}, {"Port {TCP_PRT}.": "Poort {TCP_PRT}."}, values={"TCP_PORT": "8088"})

    def test_a_translation_may_not_add_a_placeholder(self):
        with self.assertRaisesRegex(web_pages.PageError, r"nl.json.*'Opslaan \{naam\}'.*\{naam\}"):
            self.build({"a": "[[Save]]"}, {"Save": "Opslaan {naam}"})

    def test_translations_that_are_not_json_stop_the_build(self):
        with site({"a": "<p>x</p>"}, {}) as folder:
            (pathlib.Path(folder) / "lang" / "nl.json").write_text("{ nope", encoding="utf-8")
            with self.assertRaisesRegex(web_pages.PageError, "web/lang/nl.json"):
                web_pages.build(folder)

    def test_shared_files_are_put_in_and_translated(self):
        pages = self.build({"a": "<main>\n  [[>shared/html/foot.html]]\n</main>", "b": "<i>[[>shared/html/foot.html]]</i>"},
                           {"Bye": "Dag"}, shared={"html/foot.html": "<p>[[Bye]]</p>\n<p>x</p>\n"})
        self.assertEqual(html(pages, "a", "nl"), "<main>\n<p>Dag</p>\n<p>x</p>\n</main>")
        self.assertEqual(html(pages, "b", "en"), "<i><p>Bye</p>\n<p>x</p></i>")

    def test_a_page_can_put_in_a_file_of_its_own(self):
        with site({"a": "<script>[[>pages/a/a.js]]</script>"}, {}) as folder:
            (pathlib.Path(folder) / "pages/a/a.js").write_text("var a = 1;\n", encoding="utf-8")
            self.assertEqual(html(web_pages.build(folder), "a", "en"), "<script>var a=1;</script>")

    def test_a_shared_file_can_be_a_stylesheet_or_a_script(self):
        pages = self.build({"a": "<style>[[>shared/css/base.css]]</style><script>[[>shared/js/dom.js]]</script>"}, {},
                           shared={"css/base.css": "a { color: red }\n", "js/dom.js": "var a = 1;\n"})
        self.assertEqual(html(pages, "a", "en"), "<style>a{color:red}</style><script>var a=1;</script>")

    def test_a_shared_file_can_use_another(self):
        pages = self.build({"a": "[[>shared/head.html]]<p>x</p>"}, {"Hi": "Hoi"},
                           shared={"head.html": "<style>[[>shared/base.css]]</style>\n[[>shared/title.html]]\n",
                                   "base.css": "a { b: c }", "title.html": "<title>[[Hi]]</title>"})
        self.assertEqual(html(pages, "a", "nl"), "<style>a{b:c}</style>\n<title>Hoi</title><p>x</p>")

    def test_files_within_files_may_go_as_deep_as_the_limit(self):
        depth = web_pages.INCLUDE_DEPTH
        shared = {"p%d.html" % n: "[[>shared/p%d.html]]" % (n + 1) for n in range(1, depth)}
        shared["p%d.html" % depth] = "<p>x</p>"
        self.assertEqual(html(self.build({"a": "[[>shared/p1.html]]"}, {}, shared=shared), "a", "en"), "<p>x</p>")

    def test_a_file_that_uses_itself_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html.*files within files"):
            self.build({"a": "[[>shared/loop.html]]"}, {}, shared={"loop.html": "<p>[[>shared/loop.html]]</p>"})

    def test_comments_and_spare_whitespace_are_left_out(self):
        pages = self.build({"a": "<!-- top -->\n<script>\n  /* why */\n  var a = \"[[Save]]\"; // b\n</script>"},
                           {"Save": "Opslaan"})
        self.assertEqual(html(pages, "a", "nl"), '<script>var a="Opslaan";</script>')

    def test_a_script_that_cannot_be_read_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html.*never ends"):
            self.build({"a": "<script>var a = \"x;\n</script>"}, {})

    def test_english_text_that_could_break_the_page_stops_the_build(self):
        for bad in ('say "hi"', "it's", "a<b", "a\\b"):
            with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html", msg=bad):
                self.build({"a": "[[%s]]" % bad}, {bad: "x"})

    def test_a_missing_translation_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "no translation for 'Save'"):
            self.build({"a": "[[Save]]"}, {})

    def test_an_unused_translation_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "not used by any page.*'Old'"):
            self.build({"a": "[[Save]]"}, {"Save": "Opslaan", "Old": "Oud"})

    def test_a_translation_that_could_break_the_page_stops_the_build(self):
        for bad in ('say "hi"', "it's", "a<b", "a\\b", "two\nlines", "a]]b"):
            with self.assertRaises(web_pages.PageError, msg=bad):
                self.build({"a": "[[Save]]"}, {"Save": bad})

    def test_a_missing_file_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "shared/html/foot.html is missing"):
            self.build({"a": "[[>shared/html/foot.html]]"}, {})

    def test_a_value_of_the_firmware_can_be_written_anywhere(self):
        pages = self.build({"a": '<input data-max="[[@WIFI_SSID_MAX_LEN]]">'}, {}, values={"WIFI_SSID_MAX_LEN": "32"})
        self.assertEqual(html(pages, "a", "en"), '<input data-max="32">')

    def test_a_value_nobody_gave_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, r"pages/a/a.html.*\[\[@NOPE\]\]"):
            self.build({"a": "[[@NOPE]]"}, {})

    def test_a_value_inside_a_sentence_is_filled_in_in_both_languages(self):
        pages = self.build({"a": "<p>[[Port {TCP_PORT}.]]</p>"}, {"Port {TCP_PORT}.": "Poort {TCP_PORT}."}, values={"TCP_PORT": "8088"})
        self.assertEqual(html(pages, "a", "en"), "<p>Port 8088.</p>")
        self.assertEqual(html(pages, "a", "nl"), "<p>Poort 8088.</p>")

    def test_other_placeholders_are_left_for_the_browser(self):
        pages = self.build({"a": "<script>var a = \"[[For {ssid}.]]\";</script>"}, {"For {ssid}.": "Voor {ssid}."})
        self.assertEqual(html(pages, "a", "nl"), '<script>var a="Voor {ssid}.";</script>')

    def test_a_translation_must_keep_its_placeholders(self):
        with self.assertRaisesRegex(web_pages.PageError, r"nl.json.*'Maximaal tekens'.*\{max\}"):
            self.build({"a": "[[Max {max} characters]]"}, {"Max {max} characters": "Maximaal tekens"})

    def test_code_is_allowed_in_a_sentence(self):
        pages = self.build({"a": "<p>[[Open <code>piepr.local</code> now.]]</p>"},
                           {"Open <code>piepr.local</code> now.": "Open nu <code>piepr.local</code>."})
        self.assertEqual(html(pages, "a", "nl"), "<p>Open nu <code>piepr.local</code>.</p>")

    def test_b_is_allowed_in_a_sentence(self):
        pages = self.build({"a": "<p>[[Joining <b></b> now.]]</p>"}, {"Joining <b></b> now.": "Nu verbinden met <b></b>."})
        self.assertEqual(html(pages, "a", "nl"), "<p>Nu verbinden met <b></b>.</p>")

    def test_any_other_tag_in_a_sentence_stops_the_build(self):
        with self.assertRaisesRegex(web_pages.PageError, "pages/a/a.html"):
            self.build({"a": "[[Open <i>this</i>]]"}, {"Open <i>this</i>": "x"})

    def test_a_translation_must_keep_its_code(self):
        with self.assertRaisesRegex(web_pages.PageError, "nl.json.*<code>"):
            self.build({"a": "[[Open <code>x</code>]]"}, {"Open <code>x</code>": "Open x"})

    def test_the_firmware_s_values_are_read_from_its_headers(self):
        values = web_pages.firmware_values(WEB.parent)
        self.assertEqual(values["WIFI_SSID_MAX_LEN"], "32")
        self.assertEqual(values["WIFI_PASS_MIN_LEN"], "8")
        self.assertEqual(values["WIFI_PASS_MAX_LEN"], "63")
        self.assertEqual(values["TCP_PORT"], "8088")
        self.assertEqual(values["HOSTNAME"], "piepr")
        self.assertEqual(values["SETUP_AP_SSID"], "Piepr-Setup")

    def test_output_is_the_same_every_time(self):
        with site({"a": "<p>[[Save]]</p>"}, {"Save": "Opslaan"}) as folder:
            self.assertEqual(web_pages.build(folder), web_pages.build(folder))

    def test_the_real_pages_build_in_both_languages(self):
        pages = web_pages.build(WEB, web_pages.firmware_values(WEB.parent))
        self.assertEqual(sorted(pages), ["invalid", "saved", "setup", "status"])
        for name in pages:
            self.assertIn('<html lang="en">', html(pages, name, "en"))
            self.assertIn('<html lang="nl">', html(pages, name, "nl"))
            self.assertRegex(html(pages, name, "en"), "<title>[^<\\n]+</title>")
            for language in ("en", "nl"):
                self.assertNotIn("[[", html(pages, name, language))
                self.assertNotIn("<!--", html(pages, name, language))
                self.assertNotIn("/*", html(pages, name, language))

    @unittest.skipUnless(shutil.which("node"), "needs Node.js")
    def test_the_scripts_in_the_real_pages_are_valid_javascript(self):
        pages = web_pages.build(WEB, web_pages.firmware_values(WEB.parent))
        with tempfile.TemporaryDirectory() as folder:
            for name in pages:
                for language in ("en", "nl"):
                    for n, script in enumerate(re.findall(r"<script>(.*?)</script>", html(pages, name, language), re.DOTALL)):
                        path = pathlib.Path(folder) / ("%s-%s-%d.js" % (name, language, n))
                        path.write_text(script, encoding="utf-8")
                        result = subprocess.run(["node", "--check", str(path)], capture_output=True, text=True, check=False)
                        self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main()
