#define TEST_SUITE "html"
#include "test.h"

#include "html/html.h"

static html_t* parse(const char* data) {
    return html_init(data, strlen(data));
}

TEST(select_one) {
    html_t* html = parse(
        "<div class='a'><p class='x y'>one</p><p class='y'>two</p></div>"
        "<p class='y' id='last'>three</p>");
    m_string_t text;
    m_string_init(text);

    html_node_text(html_select_one(html, ".y"), text);
    CHECK_MSTR(text, "one");
    html_node_text(html_select_one(html, ".a .y:not(.x)"), text);
    CHECK_MSTR(text, "two");
    html_node_text(html_select_one(html, "#last"), text);
    CHECK_MSTR(text, "three");
    CHECK(html_select_one(html, ".missing") == NULL);
    CHECK(html_select_one(html, ".y .a") == NULL);

    m_string_clear(text);
    html_free(html);
}

TEST(node_text) {
    html_t* html = parse(
        "<div>a &amp; b<!-- no --><b> <i>c</i></b>"
        "<script>no</script><style>no</style>&eacute;</div>after");
    m_string_t text;
    m_string_init_set(text, "replaced");
    html_node_text(html_select_one(html, "div"), text);
    CHECK_MSTR(text, "a & b cé");
    m_string_clear(text);
    html_free(html);
}

TEST(broken_markup) {
    // Never closed, and not terminated after the given size
    const char data[] = "<div class=a><p>one<p class=b>two<b>three</div>EXTRA";
    html_t* html = html_init(data, strlen(data) - strlen("</div>EXTRA"));
    CHECK(html != NULL);
    m_string_t text;
    m_string_init(text);
    html_node_text(html_select_one(html, ".b"), text);
    CHECK_MSTR(text, "twothree");
    html_node_text(html_select_one(html, "html"), text);
    CHECK_MSTR(text, "onetwothree");
    m_string_clear(text);
    html_free(html);

    html = html_init("", 0);
    CHECK(html != NULL);
    CHECK(html_select_one(html, "p") == NULL);
    html_free(html);

    const char nulls[] = "<p>a\0b</p>";
    html = html_init(nulls, sizeof(nulls) - 1);
    CHECK(html_select_one(html, "p") != NULL);
    html_free(html);
}

// Within an element, like BeautifulSoup's find() and find_all()
TEST(node_select) {
    html_t* html = parse(
        "<div class='row'><span class='t'><a href='/1'>one</a><a href='/x'>x</a></span></div>"
        "<div class='row'><span class='t'><a href='/2'>two</a></span></div>"
        "<span class='t'><a href='/3'>outside</a></span>");
    html_node_array_t rows;
    html_node_array_init(rows);
    html_node_select_all((const html_node_t*)html_select_one(html, "body"), ".row", rows);
    m_string_t hrefs;
    m_string_init(hrefs);
    m_string_t value;
    m_string_init(value);
    for each(const html_node_t**, row, html_node_array_t, rows) {
        const html_node_t* link = html_node_select_one(*row, ".t a");
        if(link != NULL && html_node_attr(link, "href", value)) {
            m_string_cat_printf(hrefs, "%s ", m_string_get_cstr(value));
        }
    }
    const size_t count = html_node_array_size(rows);
    const bool missing = !html_node_attr(*html_node_array_get(rows, 0), "href", value);
    // Only descendants, not the element itself
    const bool self = html_node_select_one(*html_node_array_get(rows, 0), ".row") == NULL;
    html_node_array_clear(rows);
    m_string_clear(value);
    html_free(html);

    CHECK_INT(count, 2);
    CHECK_MSTR(hrefs, "/1 /2 ");
    m_string_clear(hrefs);
    CHECK(missing);
    CHECK(self);
}

TEST(absolute_urls) {
    html_t* html = parse(
        "<a href='/threads/1/'>a</a><img src='//cdn.example.com/x.png' data-x='/y'>"
        "<a href='https://other.com/'>b</a><a href='rel'>c</a>");
    html_absolute_urls(html, "https://f95zone.to");
    m_string_t out;
    m_string_init(out);
    html_serialize(html, out);
    html_free(html);
    CHECK(strstr(m_string_get_cstr(out), "href=\"https://f95zone.to/threads/1/\"") != NULL);
    CHECK(strstr(m_string_get_cstr(out), "src=\"https://cdn.example.com/x.png\"") != NULL);
    CHECK(strstr(m_string_get_cstr(out), "data-x=\"https://f95zone.to/y\"") != NULL);
    CHECK(strstr(m_string_get_cstr(out), "href=\"https://other.com/\"") != NULL);
    CHECK(strstr(m_string_get_cstr(out), "href=\"rel\"") != NULL);
    CHECK(strncmp(m_string_get_cstr(out), "<html>", 6) == 0);
    m_string_clear(out);
}
