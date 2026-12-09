#pragma once
// ---------------------------------------------------------------------------
// html_to_mwenv – constrained HTML → OML
//
// Output is one OML document for Window::SetOml (fb_oml_parse). Not the
// old <|tag|> string. A desktop host can parse it with the same parser
// the watch uses before the page is loaded on the device.
//
//   <text id="page" wrap="word">
//     <p><span size="4" color="FFE0">Heading</span></p>
//     <p>Body <b>bold</b> <span color="5D7F"><u>link</u></span></p>
//   </text>
//
// Supported HTML (everything else is dropped):
//   Document: html, head, title, body, meta, link (ignored)
//   Blocks:   h1–h6, p, div, br, hr, pre, blockquote
//   Inline:   span, b/strong, i/em, u, s/strike, a, code, small, big
//   Lists:    ul, ol, li
//   Tables:   table/tr/td/th → crude row text (no grid)
//   Entities: & < > " ' &nbsp; &#NN; &#xHH;
//   Style:    color:#RGB / #RRGGBB / named, on style= or color=
//   Scripts/styles/iframes/svg/img → dropped (img alt text kept)
//
// <pre> keeps its newlines as <br/>. OML's pre attribute is on <text>,
// and a page is one text node, so indentation is not preserved.
// More than 15 paragraphs become <br/> inside the current paragraph.
// OML rejects unknown tags, so dropped HTML is omitted rather than copied.
//
// Links are collected into HtmlDoc::links. The label is not stored.
// ---------------------------------------------------------------------------

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

struct HtmlLink {
    std::string href;
    std::string label;
    int index = 0;
};

struct HtmlDoc {
    std::string title;
    std::string markup;           // OML, ready for Window::SetOml
    std::vector<HtmlLink> links;
    bool ok = false;
    std::string error;
};

struct HtmlConvertOptions {
    uint16_t default_color = 0xFFFF;   // RGB565 white
    uint16_t link_color    = 0x5D7F;   // soft blue
    uint16_t code_color    = 0x07FF;   // cyan
    uint16_t muted_color   = 0xAD55;   // grey
    int base_size          = 1;        // body text size multiplier
    int max_output_chars   = 12000;
    bool emit_link_markers = true;     // append [1] after link text
};

HtmlDoc html_to_mwenv(const char* html, size_t len,
                      const HtmlConvertOptions& opt = {});

inline HtmlDoc html_to_mwenv(const std::string& html,
                             const HtmlConvertOptions& opt = {}) {
    return html_to_mwenv(html.c_str(), html.size(), opt);
}

// Plain text → one OML paragraph. Newlines become <br/>.
std::string plain_to_mwenv(const char* text, size_t len);