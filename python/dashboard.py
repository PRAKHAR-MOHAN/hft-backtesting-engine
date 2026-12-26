"""Streamlit local web dashboard for the C++20 Algorithmic Trading Backtesting Engine.

All trading, execution, portfolio, and metric calculations are performed in the C++ binary.
"""

from __future__ import annotations

import datetime
import json
import subprocess
import tempfile
from pathlib import Path

import pandas as pd
import streamlit as st

st.set_page_config(page_title="HFT Backtesting Engine", layout="wide")

ROOT_DIR = Path(__file__).resolve().parent.parent
_exe_unix = ROOT_DIR / "build" / "backtester"
_exe_win = ROOT_DIR / "build" / "backtester.exe"
DEFAULT_EXE = _exe_unix if _exe_unix.exists() else _exe_win
DATA_DIR = ROOT_DIR / "data"

STRATEGIES = ["ma_crossover", "mean_reversion", "momentum", "buy_and_hold"]


def discover_symbols() -> dict[str, Path]:
    mapping: dict[str, Path] = {}
    if DATA_DIR.exists():
        for csv_path in sorted(DATA_DIR.glob("*.csv")):
            sym = csv_path.stem.split("_")[0].upper()
            # Prefer longer *_252 datasets over 10-row test datasets if both exist
            if sym not in mapping or "_252" in csv_path.stem:
                mapping[sym] = csv_path
    return mapping


def run_cpp_engine(
    exe_path: Path,
    strategy: str,
    symbol_specs: list[str],
    start_date: str,
    end_date: str,
    capital: float,
    slippage_type: str,
    slippage_val: float,
    commission_rate: float,
    spread_bps: float,
    out_dir: Path,
) -> tuple[pd.DataFrame, pd.DataFrame, dict]:
    cmd = [
        str(exe_path),
        "--strategy",
        strategy,
        "--start",
        start_date,
        "--end",
        end_date,
        "--capital",
        str(capital),
        "--slippage-type",
        slippage_type,
        "--slippage",
        str(slippage_val),
        "--commission-rate",
        str(commission_rate),
        "--spread-bps",
        str(spread_bps),
        "--out-dir",
        str(out_dir),
    ]
    for spec in symbol_specs:
        cmd.extend(["--symbol", spec])

    proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if proc.returncode != 0:
        raise RuntimeError(f"C++ engine failed:\n{proc.stderr or proc.stdout}")

    eq_df = pd.read_csv(out_dir / "equity_curve.csv")
    eq_df["date"] = pd.to_datetime(eq_df["date"])
    trades_df = pd.read_csv(out_dir / "trade_log.csv")
    with open(out_dir / "summary.json", "r", encoding="utf-8") as f:
        summary = json.load(f)
    return eq_df, trades_df, summary


st.title("Algorithmic Trading Backtesting Engine (C++20 + Python)")
st.caption("Event-driven C++20 simulation core with zero look-ahead bias; Python/Streamlit visualization layer.")

symbol_map = discover_symbols()
if not symbol_map:
    st.error(f"No CSV data files found in {DATA_DIR}.")
    st.stop()

with st.sidebar:
    st.header("Backtest Configuration")
    exe_input = st.text_input("C++ Binary Path", value=str(DEFAULT_EXE))
    strategy = st.selectbox("Strategy", STRATEGIES, index=0)
    selected_symbols = st.multiselect(
        "Symbols",
        options=list(symbol_map.keys()),
        default=[k for k in ["AAPL", "MSFT"] if k in symbol_map] or [list(symbol_map.keys())[0]],
    )
    col_d1, col_d2 = st.columns(2)
    start_date = col_d1.date_input("Start Date", value=datetime.date(2024, 1, 2))
    end_date = col_d2.date_input("End Date", value=datetime.date(2024, 12, 31))

    capital = st.number_input("Starting Capital ($)", min_value=1000.0, value=100000.0, step=10000.0)
    slippage_type = st.selectbox("Slippage Model", ["pct", "fixed", "volume"], index=0)
    slippage_val = st.number_input(
        "Slippage Value (rate / $ / impact)", min_value=0.0, value=0.0002, step=0.0001, format="%.5f"
    )
    commission_bps = st.number_input("Commission (bps)", min_value=0.0, value=5.0, step=1.0)
    spread_bps = st.number_input("Bid-Ask Spread (bps)", min_value=0.0, value=2.0, step=0.5)

    run_clicked = st.button("Run Backtest", type="primary", use_container_width=True)

if not selected_symbols:
    st.warning("Select at least one symbol in the sidebar.")
    st.stop()

exe_path = Path(exe_input)
if not exe_path.exists():
    st.error(f"C++ executable not found at `{exe_path}`. Build `backtester.exe` first.")
    st.stop()

if run_clicked or "last_result" not in st.session_state:
    symbol_specs = [f"{sym}={symbol_map[sym]}" for sym in selected_symbols]
    comm_rate = commission_bps * 1e-4

    with st.spinner("Running C++20 backtest engine..."):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            eq_df, trades_df, summary = run_cpp_engine(
                exe_path,
                strategy,
                symbol_specs,
                start_date.isoformat(),
                end_date.isoformat(),
                capital,
                slippage_type,
                slippage_val,
                comm_rate,
                spread_bps,
                tmp_path / "selected",
            )

            comp_rows = []
            comp_curves: dict[str, pd.DataFrame] = {}
            for strat_name in STRATEGIES:
                c_eq, _, c_sum = run_cpp_engine(
                    exe_path,
                    strat_name,
                    symbol_specs,
                    start_date.isoformat(),
                    end_date.isoformat(),
                    capital,
                    slippage_type,
                    slippage_val,
                    comm_rate,
                    spread_bps,
                    tmp_path / strat_name,
                )
                comp_curves[strat_name] = c_eq.set_index("date")["total_equity"]
                comp_rows.append(c_sum)

            st.session_state["last_result"] = {
                "strategy": strategy,
                "eq_df": eq_df,
                "trades_df": trades_df,
                "summary": summary,
                "comp_df": pd.DataFrame(comp_rows),
                "comp_curves": pd.DataFrame(comp_curves),
            }

res = st.session_state["last_result"]
s = res["summary"]
net_pnl = s["final_equity"] - s["initial_capital"]

# Summary Cards
c1, c2, c3, c4 = st.columns(4)
c1.metric("Net PnL", f"${net_pnl:,.2f}", f"{s['total_return'] * 100.0:.2f}%")
c2.metric("Sharpe Ratio", f"{s['sharpe_ratio']:.3f}", f"Sortino: {s['sortino_ratio']:.3f}")
c3.metric("Max Drawdown", f"{s['max_drawdown_pct'] * 100.0:.2f}%", f"-${s['max_drawdown']:,.2f}")
c4.metric("Trades & Costs", f"{s['total_trades']} trades", f"Costs: ${s['total_transaction_costs']:,.2f}")

# Equity & Drawdown Charts
tab1, tab2, tab3 = st.tabs(["Equity & Drawdown", "Strategy Comparison", "Trade Log"])

with tab1:
    eq_df = res["eq_df"]
    st.subheader(f"Equity Curve — {res['strategy']}")
    st.line_chart(eq_df.set_index("date")[["total_equity"]])

    st.subheader("Drawdown (%)")
    dd_plot = eq_df.set_index("date")[["drawdown_pct"]] * -100.0
    st.area_chart(dd_plot)

with tab2:
    st.subheader("Side-by-Side Strategy Comparison (C++ Engine)")
    comp_df = res["comp_df"].copy()
    display_cols = [
        "strategy",
        "final_equity",
        "total_return",
        "annualized_return",
        "annualized_volatility",
        "sharpe_ratio",
        "sortino_ratio",
        "max_drawdown_pct",
        "total_trades",
        "win_rate",
        "total_transaction_costs",
    ]
    st.dataframe(comp_df[display_cols], use_container_width=True, hide_index=True)

    st.subheader("Equity Curves Across All Strategies")
    st.line_chart(res["comp_curves"])

with tab3:
    st.subheader("Trade Log")
    st.dataframe(res["trades_df"], use_container_width=True, hide_index=True)
