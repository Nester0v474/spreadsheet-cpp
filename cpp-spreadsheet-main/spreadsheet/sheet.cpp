#include "sheet.h"

#include "cell.h"
#include "common.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <optional>
#include <stack>

using namespace std::literals;

Sheet::Sheet() {
    row_count_.resize(Position::MAX_ROWS, 0);
    col_count_.resize(Position::MAX_COLS, 0);
}

void Sheet::SetCell(Position pos, std::string text) {
    ValidatePosition(pos);

    if (text.empty()) {
        ClearCell(pos);
        return;
    }

    auto it = cells_.find(pos);
    if (it != cells_.end()) {
        auto old_references = it->second->GetReferencedCells();
        for (const auto& ref : old_references) {
            dependency_graph_[ref].erase(pos);
        }
        
        it->second->Set(std::move(text));
        auto new_references = it->second->GetReferencedCells();
        
        for (const auto& ref : new_references) {
            dependency_graph_[ref].insert(pos);
        }
    } else {
        auto cell = std::make_unique<Cell>(*this);
        cell->Set(text);
        auto new_references = cell->GetReferencedCells();
        
        if (WouldCauseCircularDependency(pos, new_references)) {
            throw CircularDependencyException("Circular dependency detected");
        }
        
        for (const auto& ref : new_references) {
            dependency_graph_[ref].insert(pos);
        }
        
        cells_[pos] = std::move(cell);
        if (row_count_[pos.row]++ == 0) {
            non_empty_rows_.insert(pos.row);
        }
        if (col_count_[pos.col]++ == 0) {
            non_empty_cols_.insert(pos.col);
        }
    }
    
    InvalidateCache(pos);
}

const CellInterface* Sheet::GetCell(Position pos) const {
    ValidatePosition(pos);
    auto it = cells_.find(pos);
    return it != cells_.end() ? it->second.get() : nullptr;
}

CellInterface* Sheet::GetCell(Position pos) {
    return const_cast<CellInterface*>(
        static_cast<const Sheet*>(this)->GetCell(pos)
    );
}

void Sheet::ClearCell(Position pos) {
    ValidatePosition(pos);
    auto it = cells_.find(pos);
    if (it != cells_.end()) {
        auto references = it->second->GetReferencedCells();
        for (const auto& ref : references) {
            dependency_graph_[ref].erase(pos);
        }
        
        cells_.erase(it);
        InvalidateCache(pos);
        
        if (--row_count_[pos.row] == 0) {
            non_empty_rows_.erase(pos.row);
        }
        if (--col_count_[pos.col] == 0) {
            non_empty_cols_.erase(pos.col);
        }
    }
}

Size Sheet::GetPrintableSize() const {
    if (non_empty_rows_.empty() || non_empty_cols_.empty()) {
        return {0, 0};
    }
    
    int max_row = *non_empty_rows_.rbegin() + 1;
    int max_col = *non_empty_cols_.rbegin() + 1;
    return {max_row, max_col};
}

void Sheet::PrintValues(std::ostream& output) const {
    auto size = GetPrintableSize();
    for (int row = 0; row < size.rows; ++row) {
        for (int col = 0; col < size.cols; ++col) {
            if (col > 0) output << '\t';
            Position pos{row, col};
            auto it = cells_.find(pos);
            if (it != cells_.end()) {
                auto value = it->second->GetValue();
                if (std::holds_alternative<double>(value)) {
                    double d = std::get<double>(value);
                    if (d == static_cast<int64_t>(d)) {
                        output << static_cast<int64_t>(d);
                    } else {
                        output << d;
                    }
                } else if (std::holds_alternative<std::string>(value)) {
                    output << std::get<std::string>(value);
                } else {
                    output << std::get<FormulaError>(value).ToString();
                }
            }
        }
        output << '\n';
    }
}

void Sheet::PrintTexts(std::ostream& output) const {
    auto size = GetPrintableSize();
    for (int row = 0; row < size.rows; ++row) {
        for (int col = 0; col < size.cols; ++col) {
            if (col > 0) output << '\t';
            Position pos{row, col};
            auto it = cells_.find(pos);
            if (it != cells_.end()) {
                output << it->second->GetText();
            }
        }
        output << '\n';
    }
}

void Sheet::ValidatePosition(Position pos) const {
    if (!pos.IsValid()) throw InvalidPositionException("Invalid position");
}

bool Sheet::WouldCauseCircularDependency(Position pos, const std::vector<Position>& new_refs) const {
    std::set<Position> visited;
    std::stack<Position> stack;
    
    for (const auto& ref : new_refs) {
        stack.push(ref);
    }
    
    while (!stack.empty()) {
        Position current = stack.top();
        stack.pop();
        
        if (current == pos) {
            return true;
        }
        
        if (!visited.insert(current).second) {
            continue;
        }
        
        const auto* cell = GetCell(current);
        if (!cell) {
            continue;
        }
        
        for (const auto& ref : cell->GetReferencedCells()) {
            stack.push(ref);
        }
    }
    
    return false;
}

void Sheet::InvalidateCache(Position pos) {
    std::set<Position> visited;
    std::stack<Position> stack;
    stack.push(pos);
    
    while (!stack.empty()) {
        Position current = stack.top();
        stack.pop();
        
        if (!visited.insert(current).second) {
            continue;
        }
        
        auto it = cells_.find(current);
        if (it != cells_.end()) {
            it->second->ClearCache();
        }
        
        if (dependency_graph_.count(current)) {
            for (const auto& dependent : dependency_graph_.at(current)) {
                stack.push(dependent);
            }
        }
    }
}

std::unique_ptr<SheetInterface> CreateSheet() {
    return std::make_unique<Sheet>();
}
