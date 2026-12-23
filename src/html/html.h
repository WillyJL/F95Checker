#pragma once

#include <plat/plat.h>

// Parsed HTML document, follows the same rules as browsers for broken markup
typedef struct html_t html_t;

// Owned by the document
typedef struct html_node_t html_node_t;

// Expects UTF-8. NULL only if parsing fails, which broken markup doesn't cause.
html_t* html_init(const void* data, size_t size);
void html_free(html_t* html);

// First element in document order that matches the CSS selector, NULL if there is none
const html_node_t* html_select_one(const html_t* html, const char* selector);

// Values of the attribute on all elements that match the CSS selector, in document order
void html_select_attrs(
    const html_t* html,
    const char* selector,
    const char* attr,
    m_string_list_ptr out);

// All text inside the node, without scripts and styles
void html_node_text(const html_node_t* node, m_string_ptr text);
