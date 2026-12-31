#pragma once

#include <plat/plat.h>

// Parsed HTML document, follows the same rules as browsers for broken markup
typedef struct html_t html_t;

// Owned by the document
typedef struct html_node_t html_node_t;
M_ARRAY_DEF(html_node_array, const html_node_t*, M_PTR_OPLIST)
#define M_OPL_html_node_array_t() M_ARRAY_OPLIST(html_node_array, M_PTR_OPLIST)

// Expects UTF-8. NULL only if parsing fails, which broken markup doesn't cause.
html_t* html_init(const void* data, size_t size);
void html_free(html_t* html);

// First element in document order that matches the CSS selector, NULL if there is none
const html_node_t* html_select_one(const html_t* html, const char* selector);

// Same within the node's descendants, like BeautifulSoup's find() and find_all() on an element
const html_node_t* html_node_select_one(const html_node_t* node, const char* selector);
void html_node_select_all(const html_node_t* node, const char* selector, html_node_array_ptr out);
// False if the element doesn't have it
bool html_node_attr(const html_node_t* node, const char* attr, m_string_ptr out);

// Values of the attribute on all elements that match the CSS selector, in document order
void html_select_attrs(
    const html_t* html,
    const char* selector,
    const char* attr,
    m_string_list_ptr out);

// All text inside the node, without scripts and styles
void html_node_text(const html_node_t* node, m_string_ptr text);

// Attributes starting with / point to host instead, protocol relative ones (//) to https:, so a
// saved copy of a page still links to the site
void html_absolute_urls(html_t* html, const char* host);
void html_serialize(const html_t* html, m_string_ptr out);
