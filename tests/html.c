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
