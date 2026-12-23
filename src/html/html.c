#include "html.h"

#include <lexbor/css/css.h>
#include <lexbor/html/html.h>
#include <lexbor/selectors/selectors.h>

#define PFX "Html"

struct html_t {
    lxb_html_document_t* document;
};

html_t* html_init(const void* data, size_t size) {
    lxb_html_document_t* document = lxb_html_document_create();
    if(document == NULL) {
        PLAT_LOG_E(PFX, "Failed creating document");
        return NULL;
    }
    lxb_status_t status = lxb_html_document_parse(document, data, size);
    if(status != LXB_STATUS_OK) {
        PLAT_LOG_E(PFX, "Failed parsing document: %u", status);
        lxb_html_document_destroy(document);
        return NULL;
    }

    html_t* html = malloc(sizeof(html_t));
    html->document = document;
    return html;
}

void html_free(html_t* html) {
    lxb_html_document_destroy(html->document);
    free(html);
}

static lxb_status_t html_select_one_found(
    lxb_dom_node_t* node,
    lxb_css_selector_specificity_t spec,
    void* ctx) {
    UNUSED(spec);
    *(lxb_dom_node_t**)ctx = node;
    return LXB_STATUS_STOP;
}

static void html_select(
    const html_t* html,
    const char* selector,
    lxb_selectors_cb_f found,
    void* ctx) {
    lxb_css_parser_t* parser = lxb_css_parser_create();
    lxb_selectors_t* selectors = lxb_selectors_create();
    plat_assert(lxb_css_parser_init(parser, NULL) == LXB_STATUS_OK);
    plat_assert(lxb_selectors_init(selectors) == LXB_STATUS_OK);

    // Selectors are written by us, so an invalid one is a programming error
    lxb_css_selector_list_t* list = lxb_css_selectors_parse(
        parser,
        (const lxb_char_t*)selector,
        strlen(selector));
    plat_assert(list != NULL);

    lxb_status_t status = lxb_selectors_find(
        selectors,
        lxb_dom_interface_node(html->document),
        list,
        found,
        ctx);
    if(status != LXB_STATUS_OK) {
        PLAT_LOG_E(PFX, "Failed selecting '%s': %u", selector, status);
    }

    lxb_css_selector_list_destroy_memory(list);
    lxb_selectors_destroy(selectors, true);
    lxb_css_parser_destroy(parser, true);
}

const html_node_t* html_select_one(const html_t* html, const char* selector) {
    lxb_dom_node_t* found = NULL;
    html_select(html, selector, html_select_one_found, &found);
    return (const html_node_t*)found;
}

typedef struct {
    const char* attr;
    m_string_list_ptr out;
} html_select_attrs_t;

static lxb_status_t html_select_attrs_found(
    lxb_dom_node_t* node,
    lxb_css_selector_specificity_t spec,
    void* ctx) {
    UNUSED(spec);
    const html_select_attrs_t* select = ctx;
    size_t len = 0;
    const lxb_char_t* value = lxb_dom_element_get_attribute(
        lxb_dom_interface_element(node),
        (const lxb_char_t*)select->attr,
        strlen(select->attr),
        &len);
    if(value != NULL) {
        m_string_set_cstrn(*m_string_list_push_back_new(select->out), (const char*)value, len);
    }
    return LXB_STATUS_OK;
}

void html_select_attrs(
    const html_t* html,
    const char* selector,
    const char* attr,
    m_string_list_ptr out) {
    html_select_attrs_t select = {.attr = attr, .out = out};
    html_select(html, selector, html_select_attrs_found, &select);
}

static lexbor_action_t html_node_text_walk(lxb_dom_node_t* node, void* ctx) {
    m_string_ptr text = ctx;
    if(node->type == LXB_DOM_NODE_TYPE_ELEMENT) {
        lxb_tag_id_t tag = lxb_dom_node_tag_id(node);
        if(tag == LXB_TAG_SCRIPT || tag == LXB_TAG_STYLE) {
            return LEXBOR_ACTION_NEXT;
        }
    } else if(node->type == LXB_DOM_NODE_TYPE_TEXT) {
        const lexbor_str_t* data = &lxb_dom_interface_character_data(node)->data;
        // Parser replaces null bytes, so it's always a valid string
        m_string_cat_cstr(text, (const char*)data->data);
    }
    return LEXBOR_ACTION_OK;
}

void html_node_text(const html_node_t* node, m_string_ptr text) {
    m_string_reset(text);
    lxb_dom_node_simple_walk((lxb_dom_node_t*)node, html_node_text_walk, text);
}
