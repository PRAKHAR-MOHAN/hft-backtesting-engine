#include "bt/portfolio/metrics.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace bt {

PerformanceSummary compute_performance_metrics(const Portfolio& portfolio,
                                               double risk_free_rate,
                                               double periods_per_year) {
    PerformanceSummary s;
    s.initial_capital = portfolio.initial_cash();
    s.final_equity = portfolio.total_equity();
    s.realized_pnl = portfolio.total_realized_pnl();
    s.unrealized_pnl = portfolio.total_unrealized_pnl();
    s.total_commission = portfolio.total_commission();
    s.total_fees = portfolio.total_fees();
    s.total_slippage = portfolio.total_slippage();
    s.total_transaction_costs = s.total_commission + s.total_fees + s.total_slippage;

    if (s.initial_capital > 0.0) {
        s.total_return = (s.final_equity - s.initial_capital) / s.initial_capital;
    }

    const auto& trades = portfolio.trades();
    s.total_trades = trades.size();
    for (const auto& tr : trades) {
        if (tr.is_closing) {
            ++s.closing_trades;
            if (tr.realized_pnl > 0.0) {
                ++s.winning_trades;
            } else if (tr.realized_pnl < 0.0) {
                ++s.losing_trades;
            }
        }
    }
    if (s.closing_trades > 0) {
        s.win_rate = static_cast<double>(s.winning_trades) / static_cast<double>(s.closing_trades);
    }

    const auto& curve = portfolio.equity_curve();
    if (curve.empty()) {
        return s;
    }

    double eq_sum = 0.0;
    for (const auto& pt : curve) {
        eq_sum += pt.total_equity;
    }
    const double avg_eq = eq_sum / static_cast<double>(curve.size());
    if (avg_eq > 0.0) {
        s.turnover = portfolio.total_turnover() / avg_eq;
    }

    // Max drawdown and duration
    double peak = curve[0].total_equity;
    Timestamp peak_ts = curve[0].timestamp;
    constexpr double kNsPerDay = 86400.0 * 1e9;

    for (const auto& pt : curve) {
        if (pt.total_equity >= peak) {
            peak = pt.total_equity;
            peak_ts = pt.timestamp;
        } else {
            const double dd = peak - pt.total_equity;
            const double dd_pct = (peak > 0.0) ? (dd / peak) : 0.0;
            if (dd_pct > s.max_drawdown_pct) {
                s.max_drawdown_pct = dd_pct;
            }
            if (dd > s.max_drawdown) {
                s.max_drawdown = dd;
            }
            const double dur_days = static_cast<double>(pt.timestamp - peak_ts) / kNsPerDay;
            if (dur_days > s.max_drawdown_duration_days) {
                s.max_drawdown_duration_days = dur_days;
            }
        }
    }

    if (curve.size() < 2) {
        return s;
    }

    std::vector<double> returns;
    returns.reserve(curve.size() - 1);
    for (std::size_t i = 1; i < curve.size(); ++i) {
        if (curve[i - 1].total_equity > 0.0) {
            returns.push_back((curve[i].total_equity - curve[i - 1].total_equity) / curve[i - 1].total_equity);
        }
    }

    if (returns.size() >= 2) {
        double mean = 0.0;
        for (double r : returns) mean += r;
        mean /= static_cast<double>(returns.size());

        const double rf_per_period = risk_free_rate / periods_per_year;
        double var_sum = 0.0;
        double down_sq_sum = 0.0;
        for (double r : returns) {
            const double diff = r - mean;
            var_sum += diff * diff;
            const double excess = r - rf_per_period;
            if (excess < 0.0) {
                down_sq_sum += excess * excess;
            }
        }

        const double std_dev = std::sqrt(var_sum / static_cast<double>(returns.size() - 1));
        const double down_dev = std::sqrt(down_sq_sum / static_cast<double>(returns.size()));
        const double ann_factor = std::sqrt(periods_per_year);

        s.annualized_volatility = std_dev * ann_factor;
        if (std_dev > 1e-12) {
            s.sharpe_ratio = ((mean - rf_per_period) / std_dev) * ann_factor;
        }
        if (down_dev > 1e-12) {
            s.sortino_ratio = ((mean - rf_per_period) / down_dev) * ann_factor;
        }
    }

    const double elapsed_days = static_cast<double>(curve.back().timestamp - curve.front().timestamp) / kNsPerDay;
    const double years = (elapsed_days > 0.0)
                             ? (elapsed_days / 365.25)
                             : (static_cast<double>(returns.size()) / periods_per_year);
    if (years > 0.0 && s.initial_capital > 0.0 && s.final_equity > 0.0) {
        s.annualized_return = std::pow(s.final_equity / s.initial_capital, 1.0 / years) - 1.0;
    }

    return s;
}

} // namespace bt
