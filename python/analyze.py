"""Offline analysis and strategy comparison charts for the C++20 backtesting engine."""

from __future__ import annotations

import argparse
import json
import subprocess
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd

STRATEGIES = ["buy_and_hold", "ma_crossover", "mean_reversion", "momentum"]


def run_strategy(
    exe_path: Path,
    strategy: str,
    symbols: list[str],
    capital: float,
    out_dir: Path,
) -> tuple[pd.DataFrame, dict]:
    cmd = [
        str(exe_path),
        "--strategy",
        strategy,
        "--capital",
        str(capital),
        "--out-dir",
        str(out_dir),
    ]
    for sym in symbols:
        cmd.extend(["--symbol", sym])

    subprocess.run(cmd, check=True, capture_output=True, text=True)
    eq = pd.read_csv(out_dir / "equity_curve.csv")
    eq["date"] = pd.to_datetime(eq["date"])
    with open(out_dir / "summary.json", "r", encoding="utf-8") as f:
        summary = json.load(f)
    return eq, summary


def main() -> None:
    parser = argparse.ArgumentParser(description="Plot backtest equity, drawdown, and strategy comparison.")
    parser.add_argument("--exe", default="build/backtester.exe", help="Path to C++ backtester binary")
    parser.add_argument(
        "--symbol",
        action="append",
        default=[],
        help="Symbol spec SYM=path.csv (repeatable). Defaults to AAPL and MSFT 252-bar datasets.",
    )
    parser.add_argument("--capital", type=float, default=100000.0)
    parser.add_argument("--out-dir", default="output")
    args = parser.parse_args()

    symbols = args.symbol or ["AAPL=data/AAPL_252.csv", "MSFT=data/MSFT_252.csv"]
    exe_path = Path(args.exe)
    base_out = Path(args.out_dir)
    charts_dir = base_out / "charts"
    charts_dir.mkdir(parents=True, exist_ok=True)

    curves: dict[str, pd.DataFrame] = {}
    summaries: list[dict] = []

    for strat in STRATEGIES:
        strat_dir = base_out / strat
        eq, summary = run_strategy(exe_path, strat, symbols, args.capital, strat_dir)
        curves[strat] = eq
        summaries.append(summary)

    # 1. Equity Curve Comparison
    fig, (ax1, ax2) = plt.subplots(2, 1, figsize=(12, 8), sharex=True, gridspec_kw={"height_ratios": [2, 1]})
    for strat, df in curves.items():
        ax1.plot(df["date"], df["total_equity"], label=strat, linewidth=1.8)
        ax2.plot(df["date"], -df["drawdown_pct"] * 100.0, label=strat, linewidth=1.4)

    ax1.set_title("Strategy Comparison: Equity Curve & Drawdown")
    ax1.set_ylabel("Portfolio Equity ($)")
    ax1.grid(True, alpha=0.3)
    ax1.legend()

    ax2.set_ylabel("Drawdown (%)")
    ax2.set_xlabel("Date")
    ax2.grid(True, alpha=0.3)
    fig.tight_layout()
    fig.savefig(charts_dir / "strategy_comparison.png", dpi=150)
    plt.close(fig)

    # 2. Summary table CSV
    summary_df = pd.DataFrame(summaries)
    summary_df.to_csv(base_out / "strategy_comparison.csv", index=False)
    print(summary_df[["strategy", "final_equity", "total_return", "sharpe_ratio", "max_drawdown_pct", "total_trades"]].to_string(index=False))
    print(f"\nSaved chart to {charts_dir / 'strategy_comparison.png'}")


if __name__ == "__main__":
    main()
