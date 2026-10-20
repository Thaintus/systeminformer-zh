"""Run the portable localization checks without building or starting the app."""
import subprocess
import sys

from localize import ROOT


CHECKS = (
            ('localize.py', ['--check']),
            ('ui_strings.py', ['--check']),
            ('reviewed_tables.py', ['--check']),
            ('composed_strings.py', ['--check']),
            ('drawn_strings.py', ['--check']),
            ('smbios_strings.py', ['--check']),
            ('plugin_columns.py', ['--check']),
            ('device_strings.py', ['--check']),
            ('column_sources.py', ['--check']),
            ('graph_axes.py', ['--check']),
            ('filter_strings.py', ['--check']),
            ('choice_sources.py', ['--check']),
            ('acpi_strings.py', ['--check']),
            ('group_sources.py', ['--check']),
            ('access_strings.py', ['--check']),
            ('tab_sources.py', ['--check']),
            ('section_sources.py', ['--check']),
            ('reviewed_presentation.py', ['--check']),
            ('agent_options.py', ['--check']),
            ('graph_text_sources.py', ['--check']),
            ('combo_sources.py', ['--check']),
            ('combo_labels.py', ['--check']),
            ('callback_text_sources.py', ['--check']),
            ('menu_sources.py', ['--check']),
            ('control_caption_sources.py', ['--check']),
            ('empty_strings.py', ['--check']),
            ('documentation.py', ['--check']),
            ('schema_strings.py', ['--check']),
            ('cell_strings.py', ['--check']),
            ('typed_value_labels.py', ['--check']),
            ('tree_cell_sources.py', ['--check']),
            ('catalog_audit.py', ['--check']),
            ('test_localization.py', []))


def main():
    directory = ROOT / 'tools/localization'
    for script, arguments in CHECKS:
        print(f'Running {script} {" ".join(arguments)}', flush=True)
        subprocess.run([sys.executable, '-X', 'utf8', str(directory / script), *arguments],
                       cwd=ROOT, check=True)
    print('Portable checks passed. Native C tests and GUI checks require a complete build.', flush=True)


if __name__ == '__main__':
    main()
