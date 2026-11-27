"""Check the compiled variant 18 command line through its public interface."""

from pathlib import Path
import subprocess
import tempfile
import unittest
from xml.etree import ElementTree

PROJECT = Path(__file__).resolve().parents[1]
PROGRAM = PROJECT / "build" / "config-translator"


def run_cli(*args):
    """Run the translator and capture its separate output streams."""
    return subprocess.run(
        [PROGRAM, *args], capture_output=True, encoding="utf-8", check=False
    )


def translate(source):
    """Translate UTF-8 source or raw bytes from an actual input file."""
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory) / "input.cfg"
        payload = source.encode("utf-8") if isinstance(source, str) else source
        path.write_bytes(payload)
        return run_cli("--input", path)


class TranslatorTest(unittest.TestCase):
    """Cover the language grammar, expression semantics and CLI errors."""

    def assert_translation(self, source):
        """Return the parsed XML and any print() output for a valid program."""
        result = translate(source)
        self.assertEqual(result.returncode, 0, result.stderr)
        return ElementTree.fromstring(result.stdout), result.stderr

    def assert_error(self, source, message):
        """Check the error position and empty stdout."""
        result = translate(source)
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertRegex(result.stderr, r"input\.cfg: \d+:\d+: ")
        self.assertIn(message, result.stderr)

    def test_cli(self):
        """Exercise --help, a missing argument and a nonexistent file."""
        self.assertEqual(run_cli("--help").returncode, 0)
        self.assertEqual(run_cli("--input").returncode, 2)
        with tempfile.TemporaryDirectory() as directory:
            result = run_cli("--input", Path(directory) / "missing.cfg")
        self.assertEqual(result.returncode, 1)
        self.assertEqual(result.stdout, "")
        self.assertIn("не удалось открыть", result.stderr)

    def test_literals_comments_and_nested_dictionaries(self):
        """Check signed integers, quoted text, XML escaping and comments."""
        root, diagnostic = self.assert_translation(
            '--[[ignored\ntext ] and "quotes"]]\n'
            'dict(_Count1 = +0, Negative = -7, '
            'Nested = dict(Text = "Привет <&> --[[", Empty = dict()))'
        )
        fields = root.find("dict")
        self.assertEqual(fields.findtext("entry[@name='_Count1']/number"), "0")
        self.assertEqual(
            fields.findtext("entry[@name='Negative']/number"), "-7"
        )
        nested = fields.find("entry[@name='Nested']/dict")
        self.assertEqual(nested.findtext("entry/string"), "Привет <&> --[[")
        self.assertIsNotNone(nested.find("entry[@name='Empty']/dict"))
        self.assertEqual(diagnostic, "")

    def test_constants_and_expression_order(self):
        """Check declaration order, associativity and parentheses."""
        root, diagnostic = self.assert_translation(
            'var NUM = 9; var Alias = ^{NUM - 3 - 2}; '
            'var Name = "Текст"; var Data = dict(Key = ^{Name}); '
            'dict(Result = ^{mod(Alias + (3 - -1), 5)}, Value = ^{Data})'
        )
        self.assertEqual(
            root.findtext("dict/entry[@name='Result']/number"), "3"
        )
        self.assertEqual(root.findtext("dict/entry/dict/entry/string"), "Текст")
        self.assertEqual(diagnostic, "")

    def test_print_returns_its_argument(self):
        """Check nested print calls and keep their output separate from XML."""
        root, diagnostic = self.assert_translation(
            'dict(Count = ^{print(print(2) + 3)}, Text = ^{print("a&b")})'
        )
        self.assertEqual(root.findtext("dict/entry/number"), "5")
        self.assertEqual(root.findtext("dict/entry/string"), "a&b")
        self.assertEqual(diagnostic, "2\n5\na&b\n")

    def test_negative_remainder_at_integer_boundary(self):
        """Check signed remainders, including the minimum signed integer."""
        root, _ = self.assert_translation('^{mod(-9223372036854775808,-1)}')
        self.assertEqual(root.findtext("number"), "0")
        root, _ = self.assert_translation('^{mod(-17, 5)}')
        self.assertEqual(root.findtext("number"), "-2")

    def test_syntax_errors(self):
        """Cover invalid tokens, delimiters and unclosed constructs."""
        cases = [
            ("dict(bad = 0)", "недопустимое имя"),
            ("dict(A = 01)", "ведущие нули"),
            ("dict(A = - 1)", "между знаком числа"),
            ('dict(A = "нет)', "незакрытая строка"),
            ("--[[ нет", "незакрытый комментарий"),
            ("dict(A = 1 B = 2)", "syntax error"),
            ("var A = 1 dict()", "syntax error"),
            ("^{mod(3)}", "syntax error"),
            ("dict() dict()", "syntax error"),
            ("dict(A = @)", "недопустимый символ"),
            (b'"\xc0\x80"', "UTF-8"),
            (b'"\x01"', "XML 1.0"),
        ]
        for source, message in cases:
            with self.subTest(source=source):
                self.assert_error(source, message)

    def test_evaluation_errors(self):
        """Cover invalid references, operand types, duplicates and overflow."""
        cases = [
            ("^{Unknown}", "неизвестная константа"),
            ("var X = 1; var X = 2; dict()", "повторное объявление"),
            ("dict(A = 0, A = 1)", "повторяющийся ключ"),
            ('^{2 + "a"}', "целочисленных аргументов"),
            ("^{mod(2, 0)}", "деление на ноль"),
            ("9223372036854775808", "диапазон int64"),
            ("^{9223372036854775807 + 1}", "переполнение"),
            ("^{print(2) - Unknown}", "неизвестная константа"),
        ]
        for source, message in cases:
            with self.subTest(source=source):
                self.assert_error(source, message)

    def test_examples(self):
        """Run each submitted example and check its computed result."""
        cases = [
            ("network.cfg", "Port", "8081"),
            ("warehouse.cfg", "Stock", "17"),
            ("printing.cfg", "Copies", "12"),
        ]
        for file, key, expected in cases:
            with self.subTest(file=file):
                result = run_cli("--input", PROJECT / "examples" / file)
                self.assertEqual(result.returncode, 0, result.stderr)
                root = ElementTree.fromstring(result.stdout)
                self.assertEqual(
                    root.findtext(f"dict/entry[@name='{key}']/number"), expected
                )
