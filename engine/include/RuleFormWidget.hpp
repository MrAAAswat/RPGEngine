#pragma once
// Draws a RuleForm with ImGui: a row per condition or effect, its kind in a
// list, its argument in boxes fit for it (ArgSpec), buttons to add, wrap,
// move and remove. Only ImGui; the rules are RuleForm's.
#include "RuleForm.hpp"

class RuleFormWidget {
public:
    // True when the person changed the value: the caller writes form.Value()
    // (a text box counts when it loses focus or on Enter, not on every key).
    static bool Draw(RuleForm& form, const KindCatalog& catalog);
};
