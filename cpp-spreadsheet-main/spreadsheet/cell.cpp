#include "cell.h"
#include "sheet.h"

#include <cassert>
#include <iostream>
#include <string>
#include <optional>
#include <sstream>

using namespace std;

Cell::Cell(Sheet& sheet) : sheet_(sheet), impl_(make_unique<EmptyImpl>()) {}

Cell::~Cell() = default;

void Cell::Set(string text) {
    if (text.empty()) {
        impl_ = make_unique<EmptyImpl>();
        referenced_cells_.clear();
        cached_value_.reset();
        return;
    }

    if (text[0] == FORMULA_SIGN && text.size() > 1) {
        auto formula = ParseFormula(text.substr(1));
        referenced_cells_ = formula->GetReferencedCells(); 
        impl_ = make_unique<FormulaImpl>(move(text), sheet_);
    } else {
        referenced_cells_.clear();
        impl_ = make_unique<TextImpl>(move(text));
    }
    cached_value_.reset();
}

void Cell::Clear() {
    impl_ = make_unique<EmptyImpl>();
    referenced_cells_.clear();
    cached_value_.reset();
}

void Cell::ClearCache() {
    cached_value_.reset();
}

Cell::Value Cell::GetValue() const {
    if (!cached_value_) {
        cached_value_ = impl_->GetValue(sheet_);
    }
    return *cached_value_;
}

string Cell::GetText() const {
    return impl_->GetText();
}

vector<Position> Cell::GetReferencedCells() const {
    return referenced_cells_; 
}

bool Cell::IsReferenced() const {
    return !referenced_cells_.empty();
}

CellInterface::Value Cell::TextImpl::GetValue(const Sheet&) const {
    if (text_.empty()) return 0.0;
    if (text_[0] == ESCAPE_SIGN) return text_.substr(1);
    return text_;
}

Cell::FormulaImpl::FormulaImpl(string text, Sheet& sheet) {
    formula_ = ParseFormula(text.substr(1));
}

CellInterface::Value Cell::FormulaImpl::GetValue(const Sheet& sheet) const {
    auto result = formula_->Evaluate(sheet);
    if (holds_alternative<double>(result)) {
        return get<double>(result);
    } else {
        return get<FormulaError>(result);
    }
}

string Cell::FormulaImpl::GetText() const {
    return FORMULA_SIGN + formula_->GetExpression();
}

vector<Position> Cell::FormulaImpl::GetReferencedCells() const {
    return formula_->GetReferencedCells();
}
