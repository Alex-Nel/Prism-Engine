#pragma once

#include "PrismAPI.hpp"
#include "Color.hpp"
#include <string>



namespace Prism
{

	// ==========================================
    // Font Wrapper
    // ==========================================

    /// Non-owning handle wrapping a baked font asset.
    class PRISM_API Font
    {
    private:
        void* m_Handle;

    public:
        Font(void* raw_font = nullptr) : m_Handle(raw_font) {}

        /// Returns the underlying C `Font*` pointer.
        void* GetRaw() const { return m_Handle; }

        /// Returns whether this handle references a non-null font.
        bool IsValid() const { return m_Handle != nullptr; }
    };



    // ==========================================
    // Text Scope
    // ==========================================

    #define MAX_TEXT_LENGTH 256
    
    /// Horizontal alignment of each text line relative to its origin.
    enum class TextHorizontalAlign
    {
        Left = 0,
        Center = 1,
        Right = 2
    };

    /// Vertical alignment of a text block relative to its origin.
    enum class TextVerticalAlign
    {
        Top = 0,
        Center = 1,
        Bottom = 2
    };
    
    /// Text string and styling mirrored in layout to the C `TextScope` struct.
    struct PRISM_API TextScope
    {
    private:
        char text[MAX_TEXT_LENGTH];
    public:
        Prism::Color color;
        Prism::Font font;
        float font_size;

        /// Resets to empty white text, no font, and 32px font size.
        void Reset();
        /// Copies `value` into the fixed buffer (truncated to `MAX_TEXT_LENGTH - 1`).
        void SetText(const std::string& value);
        std::string GetText() const { return std::string(text); }
    };
}