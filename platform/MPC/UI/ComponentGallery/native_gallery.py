#!/usr/bin/env python3
"""Validate gallery bindings; optionally call the existing upstream native factories.
No SDK host IDs are invented. Output is a fragment library, not a loadable skin.
"""
import argparse
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'Screens'))
from screen_contracts import contracts

# Gallery examples only, not a second parameter schema or screen layout.
EXAMPLES = {
    'EQPage': [('dial', 'ParametricEQ', 'frequencyHz'), ('bipolar', 'ParametricEQ', 'gainDb'), ('selector', 'ParametricEQ', 'filterType'), ('action', 'Interaction', 'addBand')],
    'DynamicPage': [('dial', 'DynamicsGainComputer', 'thresholdDb'), ('dial', 'DynamicsGainComputer', 'ratio'), ('selector', 'SidechainDetector', 'source'), ('action', 'SidechainDetector', 'listen')],
    'AnalyzerPage': [('selector', 'SpectrumAnalyzer', 'source'), ('selector', 'SpectrumAnalyzer', 'fftSize')],
    'StereoPage': [('dial', 'StereoWidth', 'width'), ('bipolar', 'StereoBalance', 'balance')],
    'OutputPage': [('bipolar', 'OutputProcessing', 'outputGainDb'), ('selector', 'Limiter', 'mode'), ('action', 'OutputProcessing', 'bypass')],
}


def plan():
    result = {}
    for page, examples in EXAMPLES.items():
        entries = contracts(page)
        if any((owner, key) not in entries for _, owner, key in examples):
            raise ValueError(f'Unresolved gallery contract: {page}')
        result[page] = [dict(widget=widget, owner=owner, key=key, hostHandle=None) for widget, owner, key in examples]
    return {'status': 'unbound gallery fragments only', 'pages': result, 'meter': {'handles': ['Peak', 'Hold'], 'hostHandle': None}}


def generate(upstream, output):
    import shutil
    import tempfile
    from native_factories import build_fragments
    sys.path.insert(0, str(HERE.parent / "DesignSystem"))
    from resolve_tokens import open_style
    if output.exists():
        raise ValueError("Output directory must not exist")
    bindings = plan()
    _, values = open_style(upstream, allow_reuse=True)
    output = output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".gallery-", dir=output.parent) as tmp:
        stage = Path(tmp) / "gallery"
        assets = stage / "assets"
        assets.mkdir(parents=True)
        definitions = build_fragments(assets, values)
        (stage / "fragments.json").write_text(json.dumps(definitions, indent=2, sort_keys=True) + "\n")
        (stage / "bindings.json").write_text(json.dumps(bindings, indent=2) + "\n")
        if output.exists():
            raise ValueError("Output directory already exists")
        shutil.move(str(stage), str(output))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--plan-only', action='store_true')
    parser.add_argument('--upstream', type=Path)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--allow-upstream-reuse', action='store_true')
    args = parser.parse_args()
    if args.plan_only:
        print(json.dumps(plan(), indent=2))
    elif args.upstream and args.output and args.allow_upstream_reuse:
        generate(args.upstream, args.output)
    else:
        parser.error('Use --plan-only, or supply --upstream, --output and explicit --allow-upstream-reuse after license review')


if __name__ == '__main__':
    main()
