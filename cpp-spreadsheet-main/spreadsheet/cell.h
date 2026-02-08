#pragma once

#include "common.h"
#include "formula.h"

#include <functional>
#include <unordered_set>
#include <vector>
#include <optional>

class Sheet;

class Cell : public CellInterface {
public:
    Cell(Sheet& sheet);
    ~Cell();

    void Set(std::string text);
    void Clear();
    void ClearCache();

    Value GetValue() const override;
    std::string GetText() const override;
    std::vector<Position> GetReferencedCells() const override;

    bool IsReferenced() const;

private:
    class Impl;
    class EmptyImpl;
    class TextImpl;
    class FormulaImpl;

    Sheet& sheet_;
    std::unique_ptr<Impl> impl_;
    std::vector<Position> referenced_cells_;
    mutable std::optional<Value> cached_value_;
};

class Cell::Impl {
public:
    virtual ~Impl() = default;
    virtual Value GetValue(const Sheet& sheet) const = 0;
    virtual std::string GetText() const = 0;
    virtual std::vector<Position> GetReferencedCells() const = 0;
};

class Cell::EmptyImpl : public Impl {
public:
    Value GetValue(const Sheet&) const override { return 0.0; }
    std::string GetText() const override { return ""; }
    std::vector<Position> GetReferencedCells() const override { return {}; }
};

class Cell::TextImpl : public Impl {
public:
    explicit TextImpl(std::string text) : text_(std::move(text)) {}
    Value GetValue(const Sheet&) const override;
    std::string GetText() const override { return text_; }
    std::vector<Position> GetReferencedCells() const override { return {}; }
private:
    std::string text_;
};

class Cell::FormulaImpl : public Impl {
public:
    explicit FormulaImpl(std::string text, Sheet& sheet);
    Value GetValue(const Sheet& sheet) const override;
    std::string GetText() const override;
    std::vector<Position> GetReferencedCells() const override;
private:
    std::unique_ptr<FormulaInterface> formula_;
};
