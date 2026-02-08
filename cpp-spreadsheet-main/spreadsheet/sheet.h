#pragma once

#include "common.h"
#include "cell.h"

#include <map>
#include <set>
#include <vector>
#include <memory>
#include <functional>
#include <stack>

class Sheet : public SheetInterface {
public:
    Sheet();
    ~Sheet() = default;

    void SetCell(Position pos, std::string text) override;
    const CellInterface* GetCell(Position pos) const override;
    CellInterface* GetCell(Position pos) override;
    void ClearCell(Position pos) override;
    Size GetPrintableSize() const override;
    void PrintValues(std::ostream& output) const override;
    void PrintTexts(std::ostream& output) const override;

private:
    void ValidatePosition(Position pos) const;
    bool WouldCauseCircularDependency(Position pos, const std::vector<Position>& new_refs) const;
    void InvalidateCache(Position pos);

    std::map<Position, std::unique_ptr<Cell>> cells_;
    std::map<Position, std::set<Position>> dependency_graph_;
    std::set<int> non_empty_rows_;
    std::set<int> non_empty_cols_;
    std::vector<int> row_count_;
    std::vector<int> col_count_;
};
