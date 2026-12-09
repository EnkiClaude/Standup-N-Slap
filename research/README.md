# research/

Phase 1 work: string-model prototypes, the reference corpus, and analysis tools. None of this ships in the plugin.

```sh
pip install -r research/requirements.txt
python research/prototypes/evaluate.py        # objective comparison of the string models → research/renders/eval/
python research/prototypes/render_suite.py    # listening material + blind test set → research/renders/listening/
```

| Path | What |
|---|---|
| `prototypes/common.py` | Shared physical data (tensions, T60 curves, action, body modes), excitations, mic and pickup models |
| `prototypes/dwg_core.py` | Digital waveguide string with lumped collisions (Eco level of detail) |
| `prototypes/modal_core.py` | Modal string with K-point IEQ fingerboard collisions |
| `prototypes/fdtd_core.py` | Finite-difference stiff string with a pointwise IEQ fingerboard barrier |
| `prototypes/evaluate.py` | Slap accuracy vs. a high-resolution reference, pizz T60 and glide, CPU, fuzz |
| `prototypes/render_suite.py` | Single notes, hand slaps and a rockabilly groove per model; blind set + answer key |
| `analysis/` | Partial tracking, inharmonicity, T60, pitch glide, click/transient and spectrum (LTAS) analysis |
| `data/` | Reference corpus manifest, sources log and findings. Audio is downloaded by `fetch_corpus.py` and not committed |

The decision these support is in [`docs/design/string-core.md`](../docs/design/string-core.md).

Renders (`research/renders/`) and downloaded audio (`research/data/audio/`) are git-ignored.
