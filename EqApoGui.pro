TEMPLATE = subdirs

SUBDIRS += src tests code_editor ksyntaxhighlighting cpputils cpp-template-utils qtutils

code_editor.subdir = code-editor
ksyntaxhighlighting.subdir = code-editor/ksyntaxhighlighting

qtutils.depends = cpputils cpp-template-utils
src.depends = code_editor ksyntaxhighlighting cpputils cpp-template-utils qtutils
tests.depends = $$src.depends
