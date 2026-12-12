"""Write deterministic UTF-8 CSV inventories, or check their stored bytes."""
import csv
import io


def write_inventory(path, header, rows, check=False):
    output = io.StringIO(newline='')
    writer = csv.writer(output, lineterminator='\n')
    writer.writerow(header)
    quoted = csv.writer(output, lineterminator='\n', quoting=csv.QUOTE_ALL)
    for row in rows:
        # Keep literal separators inside quotes when a translation ends in whitespace.
        if row and isinstance(row[-1], str) and row[-1].endswith((' ', '\t')):
            quoted.writerow(row)
        else:
            writer.writerow(row)
    data = output.getvalue().encode('utf-8')
    if check:
        if not path.exists() or path.read_bytes() != data:
            raise SystemExit('Stale ' + path.name)
    else:
        path.write_bytes(data)
