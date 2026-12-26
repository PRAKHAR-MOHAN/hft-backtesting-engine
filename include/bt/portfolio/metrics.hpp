#pragma once

#include "bt/portfolio/portfolio.hpp"

namespace bt {

struct PerformanceSummary {
    double initial_capital{0.0};
    double final_equity{0.0};
    double realized_pnl{0.0};
    double unrealized_pnl{0.0};
    double total_return{0.0};
    double annualized_return{0.0};
    double annualized_volatility{0.0};
    double sharpe_ratio{0.0};
    double sortino_ratio{0.0};
    double max_drawdown{0.0};
    double max_drawdown_pct{0.0};
    double max_drawdown_duration_days{0.0};
    std::size_t total_trades{0};
    std::size_t closing_trades{0};
    std::size_t winning_trades{0};
    std::size_t losing_trades{0};
    double win_rate{0.0};
    double turnover{0.0};
    double total_commission{0.0};
    double total_fees{0.0};
    double total_slippage{0.0};
    double total_transaction_costs{0.0};
};

PerformanceSummary compute_performance_metrics(const Portfolio& portfolio,
                                               double risk_free_rate = 0.0,
                                               double periods_per_year = 252.0);

} // namespace bt
