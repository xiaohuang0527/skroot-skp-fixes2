import re, json, collections

TARGETS = [1798030035.74,1798030070.19,1798030081.37,1798030081.95,1798030084.37,
1798030084.94,1798030130.52,1798030135.72,1798030138.71,1798030160.40,1798030212.75,
1798030218.69,1798030277.20,1798030283.52,1798030284.11,1798030284.66,1798030298.79,
1798030299.51,1798030364.56,1798030380.76,1798030381.26,1798030425.60,1798030433.56,
1798030446.67,1798030451.61,1798030452.25,1798030476.27,1798030476.89,1798030550.64,
1798030550.69,1798030559.93,1798030560.49,1798030574.77,1798030579.17,1798030618.51,
1798030626.28,1798030626.88,1798030636.70,1798030637.29,1798030648.40,1798030663.17,
1798030677.64]

pat = re.compile(r'^\s*(\d+\.\d+)\s+(\d+)\s+(\d+)\s+([VDIWEF])\s+(\S+?)\s*:\s?(.*)$')
W = 0.30
buckets = [collections.Counter() for _ in TARGETS]
bucket_pids = [collections.Counter() for _ in TARGETS]
bucket_msgs = [collections.Counter() for _ in TARGETS]
digits = re.compile(r'\d+')

with open('work/loge.txt', 'r', errors='replace') as f:
    for line in f:
        m = pat.match(line)
        if not m:
            continue
        ts = float(m.group(1))
        # find matching bucket quickly (targets sorted)
        for i, t in enumerate(TARGETS):
            if t - W <= ts <= t + W:
                tag = m.group(5)
                msg = m.group(6)
                norm = digits.sub('#', msg)[:70]
                buckets[i][tag] += 1
                bucket_msgs[i][(tag, norm)] += 1
                break

n = len(TARGETS)
tagcount = collections.Counter()
for b in buckets:
    for tag in b:
        tagcount[tag] += 1
print('=== tags present in >= %d of %d buckets' % (n//2, n))
for tag, c in tagcount.most_common(60):
    if c >= n//2:
        print('%3d  %s' % (c, tag))

msgcount = collections.Counter()
for b in bucket_msgs:
    for k in b:
        msgcount[k] += 1
print('=== messages present in >= %d buckets' % (n//2))
for (tag, nm), c in msgcount.most_common(80):
    if c >= n//2:
        print('%3d  %-24s %s' % (c, tag, nm))

print('=== bucket 0..2 sample')
for i in (0, 1, 2):
    print('--- bucket', i, TARGETS[i])
    for (tag, nm), c in bucket_msgs[i].most_common(25):
        print('   ', c, tag, nm)
