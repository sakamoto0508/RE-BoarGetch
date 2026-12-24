"""python -m unittest discover -s Tests で実行する。Unrealは不要。"""
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "Content" / "Python"))
from project_doctor import assets as core  # noqa: E402

ROOTS = {"Game", "RetroRender"}


def cpp(text):
    return [(r.line, r.path) for r in core.extract_cpp(text, "a.cpp", ROOTS)]


class ExtractTest(unittest.TestCase):
    def test_object_paths(self):
        self.assertEqual(cpp('X(TEXT("/Game/A/BP_X.BP_X_C"));\nY("/Script/Engine.Texture2D\'/Game/T/T_A.T_A\'");'),
                         [(1, "/Game/A/BP_X"), (2, "/Game/T/T_A")])

    def test_comments_are_ignored(self):
        self.assertEqual(cpp('// "/Game/A"\n/* "/Game/B"\n */ F("http://x/Game/C", "/Game/D");'), [(3, "/Game/D")])

    def test_quotes_and_escapes(self):
        self.assertEqual(cpp(r'''char c='"'; F("a\"/Game/A/B"); // "/Game/C'''), [(1, "/Game/A/B")])

    def test_plugin_root_and_other_roots(self):
        self.assertEqual(cpp('F("/RetroRender/M/M_A.M_A", "/Engine/B", "/GameX/C")'), [(1, "/RetroRender/M/M_A")])

    def test_ini(self):
        text = ';/Game/No\nMap=/Game/L/Main.Main\n+PackageRedirects=(OldName="/Game/Old",NewName="/Game/New")\n'
        self.assertEqual([(r.line, r.path) for r in core.extract_ini(text, "Config/DefaultEngine.ini", ROOTS)],
                         [(2, "/Game/L/Main")])

    def test_scan_reads_plugins_and_shift_jis(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            (root / "Source").mkdir()
            (root / "Source/A.cpp").write_bytes('// 日本語\nF("/Game/武器/剣");'.encode("cp932"))
            (root / "Plugins/Foo/Source").mkdir(parents=True)
            (root / "Plugins/Foo/Content").mkdir()
            (root / "Plugins/Foo/Foo.uplugin").write_text("{}")
            (root / "Plugins/Foo/Source/B.h").write_text('F("/Foo/X");')
            roots = core.find_content_roots(root)
            self.assertEqual(roots, {"Game", "Foo"})
            self.assertEqual({r.path for r in core.scan_project(root, roots)}, {"/Game/武器/剣", "/Foo/X"})


class CheckTest(unittest.TestCase):
    def run_check(self, assets, *references):
        return [(i.severity, i.category, i.target) for i in core.check(assets, list(references))]

    def test_missing_path(self):
        self.assertEqual(self.run_check([], core.CodeReference("Source/A.cpp", 3, "/Game/X")),
                         [(core.ERROR, "見つからないパス", "Source/A.cpp:3")])
        self.assertEqual(self.run_check([], core.CodeReference("Source/Tests/A.cpp", 3, "/Game/X"))[0][0], core.INFO)

    def test_case_folder_and_dynamic_are_not_missing(self):
        a = core.Asset("/Game/Dir/BP_A", "Blueprint")
        for path in ("/game/dir/bp_a", "/Game/Dir/", "/Game/Dir", "/Game/Dir/%s", "/Game/Test/UEDPIE_0_L"):
            self.assertEqual([i for i in self.run_check([a], core.CodeReference("A.cpp", 1, path)) if i[1] == "見つからないパス"], [], path)

    def test_code_uses_redirector(self):
        assets = [core.Asset("/Game/Old/A", "ObjectRedirector", redirect_to="/Game/New/A"),
                  core.Asset("/Game/New/A", "Blueprint", ["/Game/Old/A"])]
        result = self.run_check(assets, core.CodeReference("A.cpp", 1, "/Game/Old/A"))
        self.assertEqual([r[1] for r in result], ["古いパスの直書き", "残っているリダイレクタ"])

    def test_unused(self):
        assets = [core.Asset("/Game/Used", "Texture2D", ["/Game/Map"]), core.Asset("/Game/Map", "World"),
                  core.Asset("/Game/Self", "Blueprint", ["/Game/Self"]), core.Asset("/Game/Code", "Blueprint"),
                  core.Asset("/Game/Dir/InFolder", "Blueprint"),
                  core.Asset("/Game/Old", "ObjectRedirector", redirect_to="/Game/OnlyRedirector"),
                  core.Asset("/Game/OnlyRedirector", "Texture2D", ["/Game/Old"])]
        result = self.run_check(assets, core.CodeReference("A.cpp", 1, "/Game/Code"), core.CodeReference("A.cpp", 2, "/Game/Dir/"))
        self.assertEqual([r[2] for r in result if r[1] == "未使用の候補"], ["/Game/OnlyRedirector", "/Game/Self"])

    def test_root_only_literal_does_not_use_everything(self):
        for path in ("/Game/", "/Game"):
            result = self.run_check([core.Asset("/Game/A/X", "Texture2D")], core.CodeReference("A.cpp", 1, path))
            self.assertEqual([r[1] for r in result if r[1] == "未使用の候補"], ["未使用の候補"], path)

    def test_duplicates_need_same_class(self):
        assets = [core.Asset("/Game/A/X", "Texture2D", ["/Game/M"]), core.Asset("/Game/B/x", "Texture2D", ["/Game/M"]),
                  core.Asset("/Game/C/X", "Material", ["/Game/M"])]
        self.assertEqual(self.run_check(assets), [(core.INFO, "同じ名前のアセット", "X")])

    def test_copied_folder_is_grouped(self):
        assets = [core.Asset(f"{root}/Lobby/Meshes/SM_{i}", "StaticMesh", ["/Game/M"])
                  for root in ("/Game", "/Game/Proj/Levels") for i in range(12)]
        issues = core.check(assets, [])
        self.assertEqual([(i.category, i.target) for i in issues], [("重複したフォルダ", "/Game")])
        self.assertIn("/Game/Proj/Levels と、同じ名前・種類のアセットが12組", issues[0].message)

    def test_copied_folder_does_not_depend_on_name_order(self):
        # /Game/A... は /Game/Proj より前、/Game/Z... は後に並ぶ
        assets = [core.Asset(f"{root}/{sub}/{sub}_{i}", "Texture2D", ["/Game/M"])
                  for root in ("/Game", "/Game/Proj") for sub in ("Art", "Zoo") for i in range(6)]
        self.assertEqual([i.category for i in core.check(assets, [])], ["重複したフォルダ"])

    def test_missing_path_in_config_is_warning(self):
        self.assertEqual(self.run_check([], core.CodeReference("Config/DefaultGame.ini", 1, "/Game/X"))[0][0], core.WARNING)


if __name__ == "__main__":
    unittest.main()
