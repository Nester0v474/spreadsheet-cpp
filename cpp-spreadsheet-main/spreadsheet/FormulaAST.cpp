#include "FormulaAST.h"
#include "formula.h"
#include "sheet.h"

#include "FormulaBaseListener.h"
#include "FormulaLexer.h"
#include "FormulaParser.h"

#include <cassert>
#include <cmath>
#include <memory>
#include <optional>
#include <sstream>

namespace ASTImpl {

enum ExprPrecedence {
    EP_ADD,
    EP_SUB,
    EP_MUL,
    EP_DIV,
    EP_UNARY,
    EP_ATOM,
    EP_END,
};

enum PrecedenceRule {
    PR_NONE = 0b00,
    PR_LEFT = 0b01,
    PR_RIGHT = 0b10,
    PR_BOTH = PR_LEFT | PR_RIGHT,
};

constexpr PrecedenceRule PRECEDENCE_RULES[EP_END][EP_END] = {
    {PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    {PR_RIGHT, PR_RIGHT, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    {PR_BOTH, PR_BOTH, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    {PR_BOTH, PR_BOTH, PR_RIGHT, PR_RIGHT, PR_NONE, PR_NONE},
    {PR_BOTH, PR_BOTH, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
    {PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE, PR_NONE},
};

class Expr {
public:
    virtual ~Expr() = default;
    virtual void Print(std::ostream& out) const = 0;
    virtual void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const = 0;
    virtual FormulaInterface::Value Evaluate(const SheetInterface& sheet) const = 0;
    virtual ExprPrecedence GetPrecedence() const = 0;

    void PrintFormula(std::ostream& out, ExprPrecedence parent_precedence,
                      bool right_child = false) const {
        auto precedence = GetPrecedence();
        auto mask = right_child ? PR_RIGHT : PR_LEFT;
        bool parens_needed = PRECEDENCE_RULES[parent_precedence][precedence] & mask;
        if (parens_needed) {
            out << '(';
        }

        DoPrintFormula(out, precedence);

        if (parens_needed) {
            out << ')';
        }
    }
};

namespace {
class BinaryOpExpr final : public Expr {
public:
    enum Type : char {
        Add = '+',
        Subtract = '-',
        Multiply = '*',
        Divide = '/',
    };

    explicit BinaryOpExpr(Type type, std::unique_ptr<Expr> lhs, std::unique_ptr<Expr> rhs)
        : type_(type), lhs_(std::move(lhs)), rhs_(std::move(rhs)) {
    }

    void Print(std::ostream& out) const override {
        out << '(' << static_cast<char>(type_) << ' ';
        lhs_->Print(out);
        out << ' ';
        rhs_->Print(out);
        out << ')';
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const override {
        lhs_->PrintFormula(out, precedence);
        out << static_cast<char>(type_);
        rhs_->PrintFormula(out, precedence, true);
    }

    ExprPrecedence GetPrecedence() const override {
        switch (type_) {
            case Add: return EP_ADD;
            case Subtract: return EP_SUB;
            case Multiply: return EP_MUL;
            case Divide: return EP_DIV;
            default: assert(false); return static_cast<ExprPrecedence>(INT_MAX);
        }
    }

   FormulaInterface::Value Evaluate(const SheetInterface& sheet) const override {
    auto lhs_val = lhs_->Evaluate(sheet);
    auto rhs_val = rhs_->Evaluate(sheet);
    
    if (std::holds_alternative<FormulaError>(lhs_val)) return lhs_val;
    if (std::holds_alternative<FormulaError>(rhs_val)) return rhs_val;
    
    double lhs_num = std::get<double>(lhs_val);
    double rhs_num = std::get<double>(rhs_val);
    
    double result;
    switch (type_) {
        case Add: 
            result = lhs_num + rhs_num;
            break;
        case Subtract: 
            result = lhs_num - rhs_num;
            break;
        case Multiply: 
            result = lhs_num * rhs_num;
            break;
        case Divide: 
            result = lhs_num / rhs_num; 
            break;
        default: assert(false); return 0.0;
    }
    
    if (!std::isfinite(result)) {
        return FormulaError(FormulaError::Category::Arithmetic);
    }
    return result;
}

private:
    Type type_;
    std::unique_ptr<Expr> lhs_;
    std::unique_ptr<Expr> rhs_;
};

class UnaryOpExpr final : public Expr {
public:
    enum Type : char {
        UnaryPlus = '+',
        UnaryMinus = '-',
    };

    explicit UnaryOpExpr(Type type, std::unique_ptr<Expr> operand)
        : type_(type), operand_(std::move(operand)) {
    }

    void Print(std::ostream& out) const override {
        out << '(' << static_cast<char>(type_) << ' ';
        operand_->Print(out);
        out << ')';
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence precedence) const override {
        out << static_cast<char>(type_);
        operand_->PrintFormula(out, precedence);
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_UNARY;
    }

    FormulaInterface::Value Evaluate(const SheetInterface& sheet) const override {
        auto operand_val = operand_->Evaluate(sheet);
        if (std::holds_alternative<FormulaError>(operand_val)) return operand_val;
        
        double operand_num = std::get<double>(operand_val);
        switch (type_) {
            case UnaryPlus: 
                return operand_num;
            case UnaryMinus: {
                double result = -operand_num;
                if (!std::isfinite(result)) {
                    return FormulaError(FormulaError::Category::Arithmetic);
                }
                return result;
            }
            default: 
                assert(false); 
                return 0.0;
        }
    }

private:
    Type type_;
    std::unique_ptr<Expr> operand_;
};

class CellExpr final : public Expr {
public:
    explicit CellExpr(Position cell) : cell_(cell) {
    }

    void Print(std::ostream& out) const override {
        if (!cell_.IsValid()) {
            out << FormulaError::Category::Ref;
        } else {
            out << cell_.ToString();
        }
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence) const override {
        Print(out);
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_ATOM;
    }

    FormulaInterface::Value Evaluate(const SheetInterface& sheet) const override {
        if (!cell_.IsValid()) return FormulaError(FormulaError::Category::Ref);
        
        const CellInterface* cell = sheet.GetCell(cell_);
        if (!cell) return 0.0;
        
        auto value = cell->GetValue();
        if (std::holds_alternative<double>(value)) {
            return std::get<double>(value);
        } else if (std::holds_alternative<std::string>(value)) {
            const std::string& text = std::get<std::string>(value);
            if (text.empty()) return 0.0;
            
            try {
                size_t pos;
                double result = std::stod(text, &pos);
                if (pos != text.size()) return FormulaError(FormulaError::Category::Value);
                return result;
            } catch (...) {
                return FormulaError(FormulaError::Category::Value);
            }
        } else {
            return std::get<FormulaError>(value);
        }
    }

private:
    Position cell_;
};

class NumberExpr final : public Expr {
public:
    explicit NumberExpr(double value) : value_(value) {
    }

    void Print(std::ostream& out) const override {
        out << value_;
    }

    void DoPrintFormula(std::ostream& out, ExprPrecedence) const override {
        out << value_;
    }

    ExprPrecedence GetPrecedence() const override {
        return EP_ATOM;
    }

    FormulaInterface::Value Evaluate(const SheetInterface&) const override {
        return value_;
    }

private:
    double value_;
};

class ParseASTListener final : public FormulaBaseListener {
public:
    std::unique_ptr<ASTImpl::Expr> MoveRoot() {
        assert(args_.size() == 1);
        auto root = std::move(args_.front());
        args_.clear();
        return root;
    }

    std::forward_list<Position> MoveCells() {
        return std::move(cells_);
    }

    void exitUnaryOp(FormulaParser::UnaryOpContext* ctx) override {
        assert(args_.size() >= 1);
        auto operand = std::move(args_.back());

        UnaryOpExpr::Type type;
        if (ctx->SUB()) type = UnaryOpExpr::UnaryMinus;
        else type = UnaryOpExpr::UnaryPlus;

        args_.back() = std::make_unique<UnaryOpExpr>(type, std::move(operand));
    }

    void exitLiteral(FormulaParser::LiteralContext* ctx) override {
        double value = 0;
        std::string valueStr = ctx->NUMBER()->getSymbol()->getText();
        std::istringstream in(valueStr);
        in >> value;
        if (!in) throw ParsingError("Invalid number: " + valueStr);

        args_.push_back(std::make_unique<NumberExpr>(value));
    }

    void exitCell(FormulaParser::CellContext* ctx) override {
        std::string value_str = ctx->CELL()->getSymbol()->getText();
        auto value = Position::FromString(value_str);
        if (!value.IsValid()) throw FormulaException("Invalid position: " + value_str);

        cells_.push_front(value);
        args_.push_back(std::make_unique<CellExpr>(cells_.front()));
    }

    void exitBinaryOp(FormulaParser::BinaryOpContext* ctx) override {
        assert(args_.size() >= 2);
        auto rhs = std::move(args_.back());
        args_.pop_back();
        auto lhs = std::move(args_.back());

        BinaryOpExpr::Type type;
        if (ctx->ADD()) type = BinaryOpExpr::Add;
        else if (ctx->SUB()) type = BinaryOpExpr::Subtract;
        else if (ctx->MUL()) type = BinaryOpExpr::Multiply;
        else type = BinaryOpExpr::Divide;

        args_.back() = std::make_unique<BinaryOpExpr>(type, std::move(lhs), std::move(rhs));
    }

    void visitErrorNode(antlr4::tree::ErrorNode* node) override {
        throw ParsingError("Error when parsing: " + node->getSymbol()->getText());
    }

private:
    std::vector<std::unique_ptr<ASTImpl::Expr>> args_;
    std::forward_list<Position> cells_;
};

class BailErrorListener : public antlr4::BaseErrorListener {
public:
    void syntaxError(antlr4::Recognizer*, antlr4::Token*,
                     size_t, size_t, const std::string& msg,
                     std::exception_ptr) override {
        throw ParsingError("Error when lexing: " + msg);
    }
};

}  // namespace
}  // namespace ASTImpl

FormulaAST ParseFormulaAST(std::istream& in) {
    using namespace antlr4;

    ANTLRInputStream input(in);
    FormulaLexer lexer(&input);
    ASTImpl::BailErrorListener error_listener;
    lexer.removeErrorListeners();
    lexer.addErrorListener(&error_listener);

    CommonTokenStream tokens(&lexer);
    FormulaParser parser(&tokens);
    auto error_handler = std::make_shared<BailErrorStrategy>();
    parser.setErrorHandler(error_handler);
    parser.removeErrorListeners();

    tree::ParseTree* tree = parser.main();
    ASTImpl::ParseASTListener listener;
    tree::ParseTreeWalker::DEFAULT.walk(&listener, tree);

    return FormulaAST(listener.MoveRoot(), listener.MoveCells());
}

FormulaAST ParseFormulaAST(const std::string& in_str) {
    std::istringstream in(in_str);
    return ParseFormulaAST(in);
}

void FormulaAST::PrintCells(std::ostream& out) const {
    for (auto cell : cells_) {
        out << cell.ToString() << ' ';
    }
}

void FormulaAST::Print(std::ostream& out) const {
    root_expr_->Print(out);
}

void FormulaAST::PrintFormula(std::ostream& out) const {
    root_expr_->PrintFormula(out, ASTImpl::EP_ATOM);
}

FormulaInterface::Value FormulaAST::Execute(const SheetInterface& sheet) const {
    return root_expr_->Evaluate(sheet);
}

FormulaAST::FormulaAST(std::unique_ptr<ASTImpl::Expr> root_expr, std::forward_list<Position> cells)
    : root_expr_(std::move(root_expr)), cells_(std::move(cells)) {
    cells_.sort();
    cells_.unique();
}

FormulaAST::~FormulaAST() = default;
