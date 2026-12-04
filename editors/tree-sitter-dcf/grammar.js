/// <reference types="tree-sitter-cli/dsl" />
// Tree-sitter grammar for DCF 0.5 data files (.dcf) and schemas (.schema.dcf).

module.exports = grammar({
  name: "dcf",

  word: ($) => $.identifier,

  extras: ($) => [/[ \t\r\n]+/, $.schema_directive, $.doc_comment, $.comment, $.block_comment],

  conflicts: ($) => [
    [$.schema_rule],
    [$.type_alias],
    [$.schema_use, $.choice_item],
  ],

  rules: {
    document: ($) =>
      repeat(choice($.use_statement, $.extend_statement, $.type_alias, $.schema_rule, $.member)),

    schema_directive: (_) => token(prec(3, seq("//@schema", /[^\r\n]*/))),
    doc_comment: (_) => token(prec(2, seq("///", /[^\r\n]*/))),
    comment: (_) => token(prec(1, seq("//", /[^\r\n]*/))),
    block_comment: (_) => token(seq("/*", /[^*]*\*+([^/*][^*]*\*+)*/, "/")),

    use_path: ($) =>
      choice($.quoted_string, $.raw_string, $.bare_word, alias($.identifier, $.bare_word)),

    use_statement: ($) => seq("use", field("path", $.use_path), optional(",")),
    extend_statement: ($) => seq("extend", field("path", $.use_path), optional(",")),

    schema_use: ($) => seq("use", field("path", $.use_path)),
    value_use: ($) => seq("use", field("path", $.use_path)),

    type_alias: ($) =>
      seq(
        "type",
        field("name", $.identifier),
        "=",
        field("type", $.schema_type),
        repeat($.modifier),
        optional(",")
      ),

    schema_rule: ($) =>
      seq(
        field("key", $.key_segment),
        optional(field("optional", "?")),
        ":",
        field("type", $.schema_type),
        optional(seq("=", field("default", $.value))),
        repeat($.modifier),
        optional(",")
      ),

    schema_type: ($) =>
      choice(
        $.choice_type,
        $.schema_use,
        $.schema_table,
        $.schema_list,
        $.schema_map,
        $.primitive_type,
        $.quoted_string,
        $.raw_string,
        $.boolean,
        $.duration,
        $.size,
        $.float,
        $.integer,
        $.type_ref
      ),

    schema_table: ($) =>
      seq("{", repeat(choice($.use_statement, $.extend_statement, $.schema_rule)), "}"),

    schema_list: ($) => seq("[", $.schema_type, repeat($.modifier), "]"),

    schema_map_key: ($) => seq("(", $.schema_type, repeat($.modifier), ")"),

    schema_map: ($) =>
      seq(
        "map",
        optional(field("key", $.schema_map_key)),
        "{",
        field("value", $.schema_type),
        repeat($.modifier),
        "}"
      ),

    choice_type: ($) =>
      prec.left(seq($.choice_item, repeat1(seq("|", $.choice_item)))),

    choice_item: ($) =>
      choice(
        $.schema_use,
        $.schema_table,
        $.quoted_string,
        $.raw_string,
        $.boolean,
        $.duration,
        $.size,
        $.float,
        $.integer,
        alias($.primitive_type, $.bare_word),
        alias($.format_name, $.bare_word),
        alias(choice("type", "use", "extend", "map", "min", "max", "format"), $.bare_word),
        $.type_ref,
        $.bare_word
      ),

    primitive_type: (_) =>
      choice(
        "string",
        "bool",
        "int",
        "i8",
        "i16",
        "i32",
        "i64",
        "u8",
        "u16",
        "u32",
        "u64",
        "isize",
        "usize",
        "float",
        "f32",
        "f64",
        "duration",
        "size",
        "any"
      ),

    type_ref: ($) => $.identifier,

    format_name: (_) =>
      choice(
        "url",
        "email",
        "ip",
        "ipv4",
        "ipv6",
        "host",
        "hostport",
        "semver",
        "date",
        "rfc3339",
        "uuid"
      ),

    modifier: ($) =>
      choice(
        seq(
          field("name", choice("min", "max")),
          field("value", choice($.duration, $.size, $.float, $.integer))
        ),
        seq(
          field("name", "format"),
          field("format", choice($.format_name, $.identifier))
        )
      ),

    member: ($) =>
      seq(
        field("key", $.dotted_key),
        choice(seq("=", field("value", $.value)), field("value", $.table)),
        optional(",")
      ),

    dotted_key: ($) => seq($.key_segment, repeat(seq(".", $.key_segment))),

    key_segment: ($) =>
      choice(
        $.identifier,
        $.quoted_string,
        alias(
          choice(
            "type",
            "use",
            "extend",
            "map",
            "min",
            "max",
            "format",
            "true",
            "false",
            "string",
            "bool",
            "int",
            "i8",
            "i16",
            "i32",
            "i64",
            "u8",
            "u16",
            "u32",
            "u64",
            "isize",
            "usize",
            "float",
            "f32",
            "f64",
            "duration",
            "size",
            "any",
            "url",
            "email",
            "ip",
            "ipv4",
            "ipv6",
            "host",
            "hostport",
            "semver",
            "date",
            "rfc3339",
            "uuid"
          ),
          $.identifier
        )
      ),

    value: ($) => choice($.value_use, $.table, $.list, $.block_string, $.scalar),

    table: ($) => seq("{", repeat(choice($.use_statement, $.extend_statement, $.member)), "}"),
    list: ($) => seq("[", repeat(seq($.value, optional(","))), "]"),

    scalar: ($) =>
      choice(
        $.quoted_string,
        $.raw_string,
        $.boolean,
        $.duration,
        $.size,
        $.float,
        $.integer,
        $.bare_word,
        alias($.identifier, $.bare_word),
        alias($.primitive_type, $.bare_word),
        alias($.format_name, $.bare_word),
        alias(choice("type", "map", "min", "max", "format"), $.bare_word)
      ),

    boolean: (_) => choice("true", "false"),
    duration: (_) =>
      token(
        prec(
          4,
          /(?:0|[1-9](?:_?[0-9])*)(?:ns|us|ms|s|m|h|d)/
        )
      ),
    size: (_) =>
      token(
        prec(
          4,
          /(?:0|[1-9](?:_?[0-9])*)(?:KiB|MiB|GiB|TiB|KB|MB|GB|TB|B)/
        )
      ),
    float: (_) =>
      token(
        prec(
          3,
          /-?(?:0|[1-9](?:_?[0-9])*)(?:\.[0-9](?:_?[0-9])*(?:[eE][+-]?[0-9](?:_?[0-9])*)?|[eE][+-]?[0-9](?:_?[0-9])*)/
        )
      ),
    integer: (_) =>
      token(
        prec(
          2,
          choice(
            /-?0x[0-9a-fA-F](?:_?[0-9a-fA-F])*/,
            /-?0o[0-7](?:_?[0-7])*/,
            /-?0b[01](?:_?[01])*/,
            /-?(?:0|[1-9](?:_?[0-9])*)/
          )
        )
      ),

    escape_sequence: (_) =>
      token.immediate(seq("\\", choice('"', "\\", "n", "r", "t", /u\{[0-9a-fA-F]{1,6}\}/))),

    quoted_string: ($) =>
      seq(
        '"',
        repeat(choice(token.immediate(/[^"\\\r\n]+/), $.escape_sequence)),
        '"'
      ),

    raw_string: (_) => token(seq("`", /[^`\r\n]*/, "`")),

    block_string: (_) =>
      token(
        seq(
          '"""',
          /[ \t]*\r?\n/,
          repeat(choice(/[^"]+/, /"[^"]/, /""[^"]/)),
          '"""'
        )
      ),

    identifier: (_) => /[A-Za-z_][A-Za-z0-9_]*/,

    // Matches bare words containing punctuation (paths, host:port, flags, etc.)
    // or starting with "/" or "." (not before a digit), without lookahead and
    // never matching "//" (which starts a comment).
    bare_word: (_) =>
      token(
        choice(
          /[A-Za-z_][A-Za-z0-9_]*(?:[\-.:@+]|\/[A-Za-z0-9_\-.:@+])(?:[A-Za-z0-9_\-.:@+]|\/[A-Za-z0-9_\-.:@+])*\/?/,
          /[A-Za-z_][A-Za-z0-9_]*\//,
          /\/(?:[A-Za-z0-9_\-.:@+](?:[A-Za-z0-9_\-.:@+]|\/[A-Za-z0-9_\-.:@+])*\/?)?/,
          /\.(?:(?:[A-Za-z_\-.:@+]|\/[A-Za-z0-9_\-.:@+])(?:[A-Za-z0-9_\-.:@+]|\/[A-Za-z0-9_\-.:@+])*\/?)?/
        )
      ),
  },
});
