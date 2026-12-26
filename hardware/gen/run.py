import pickle, sys
from design import VARIANTS
from route import route
from drc import check
for v in VARIANTS:
    b, tr, vi, code, log = route(v)
    err = check(b, tr, vi)
    print(b.name, 'router', code, 'DRC errors', len(err), err[:6])
    pickle.dump((v, b, tr, vi, err), open(f'/tmp/{b.name}.pkl', 'wb'))
