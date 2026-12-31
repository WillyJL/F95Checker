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
    lxb_dom_node_t* root,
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

    lxb_status_t status = lxb_selectors_find(selectors, root, list, found, ctx);
    if(status != LXB_STATUS_OK) {
        PLAT_LOG_E(PFX, "Failed selecting '%s': %u", selector, status);
    }

    lxb_css_selector_list_destroy_memory(list);
    lxb_selectors_destroy(selectors, true);
    lxb_css_parser_destroy(parser, true);
}

static lxb_dom_node_t* html_root(const html_t* html) {
    return lxb_dom_interface_node(html->document);
}

const html_node_t* html_select_one(const html_t* html, const char* selector) {
    return html_node_select_one((const html_node_t*)html_root(html), selector);
}

const html_node_t* html_node_select_one(const html_node_t* node, const char* selector) {
    lxb_dom_node_t* found = NULL;
    html_select((lxb_dom_node_t*)node, selector, html_select_one_found, &found);
    return (const html_node_t*)found;
}

static lxb_status_t html_select_all_found(
    lxb_dom_node_t* node,
    lxb_css_selector_specificity_t spec,
    void* ctx) {
    UNUSED(spec);
    html_node_array_push_back(*(html_node_array_t*)ctx, (const html_node_t*)node);
    return LXB_STATUS_OK;
}

void html_node_select_all(const html_node_t* node, const char* selector, html_node_array_ptr out) {
    html_select((lxb_dom_node_t*)node, selector, html_select_all_found, (html_node_array_t*)out);
}

bool html_node_attr(const html_node_t* node, const char* attr, m_string_ptr out) {
    size_t len = 0;
    const lxb_char_t* value = lxb_dom_element_get_attribute(
        lxb_dom_interface_element((lxb_dom_node_t*)node),
        (const lxb_char_t*)attr,
        strlen(attr),
        &len);
    if(value == NULL) return false;
    m_string_set_cstrn(out, (const char*)value, len);
    return true;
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
    html_select(html_root(html), selector, html_select_attrs_found, &select);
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

typedef struct {
    const char* host;
    m_string_t value;
} html_absolute_t;

static lexbor_action_t html_absolute_walk(lxb_dom_node_t* node, void* ctx) {
    html_absolute_t* absolute = ctx;
    if(node->type != LXB_DOM_NODE_TYPE_ELEMENT) return LEXBOR_ACTION_OK;
    lxb_dom_element_t* element = lxb_dom_interface_element(node);
    for(lxb_dom_attr_t* attr = lxb_dom_element_first_attribute(element); attr != NULL;
        attr = lxb_dom_element_next_attribute(attr)) {
        size_t len = 0;
        const lxb_char_t* value = lxb_dom_attr_value(attr, &len);
        if(value == NULL || len == 0 || value[0] != '/') continue;
        if(len > 1 && value[1] == '/') {
            m_string_printf(absolute->value, "https:%.*s", (int)len, (const char*)value);
        } else {
            m_string_printf(
                absolute->value,
                "%s%.*s",
                absolute->host,
                (int)len,
                (const char*)value);
        }
        lxb_dom_attr_set_value(
            attr,
            (const lxb_char_t*)m_string_get_cstr(absolute->value),
            m_string_size(absolute->value));
    }
    return LEXBOR_ACTION_OK;
}

void html_absolute_urls(html_t* html, const char* host) {
    html_absolute_t absolute = {.host = host};
    m_string_init(absolute.value);
    lxb_dom_node_simple_walk(html_root(html), html_absolute_walk, &absolute);
    m_string_clear(absolute.value);
}

static lxb_status_t html_serialize_cb(const lxb_char_t* data, size_t len, void* ctx) {
    m_string_cat_printf(ctx, "%.*s", (int)len, (const char*)data);
    return LXB_STATUS_OK;
}

void html_serialize(const html_t* html, m_string_ptr out) {
    m_string_reset(out);
    lxb_html_serialize_tree_cb(html_root(html), html_serialize_cb, out);
}
