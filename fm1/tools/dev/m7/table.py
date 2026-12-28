"""bench.c's lines as a table: python3 table.py out.txt MHZ"""
import sys

rows = [l.strip().split(',') for l in open(sys.argv[1]) if l.count(',') == 5]
block = 256 / 44100 * float(sys.argv[2]) * 1e6      # cycles a block
idle = int(rows[0][4]) * 40                         # 40 instructions a tick
engines = {}
for name, _, preset, notes, mean, most in rows[1:]:
    engines.setdefault(name, []).append(((int(mean) * 40 - idle) / block * 100, (int(most) * 40 - idle) / block * 100, preset, notes))
print('%% of the time at %s MHz and one instruction a cycle; idle %.1f' % (sys.argv[2], idle / block * 100))
for name, v in engines.items():
    v.sort()
    x = v[-1]
    print('%-6s typical %5.1f  heaviest %5.1f (%s, notes: %s)  longest block %5.1f' % (name, v[len(v) // 2][0], x[0], x[2], x[3], max(b[1] for b in v)))
