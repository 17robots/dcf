/// <reference types="tree-sitter-cli/dsl" />
// Tree-sitter grammar for DCF 0.4 data files (.dcf) and schemas (.schema.dcf).

module.exports = grammar({
  name: "dcf",

  extras: ($) => [/[ \t\r\n]+/, $.doc_comment, $.comment],

  rules: {
    document: ($) => repeat(choice($.type_alias, $.schema_rule, $.member)),

    doc_comment: (_) => token(seq("///", /[^\r\n]*/)),
    comment: (_) => token(seq("//", /[^\r\n]*/)),

    type_alias: ($) =>
      seq("type", field("name", $.identifier), "=", field("type", $.schema_type), repeat($.limit)),

    schema_rule: ($) =>
      seq(
        field("key", $.key_segment),
        optional(field("optional", "?")),
        ":",
        field("type", $.schema_type),
        optional(seq("=", field("default", $.value))),
        repeat($.limit)
      ),

    schema_type: ($) =>
      choice(
        $.schema_union,
        $.schema_table,
        $.schema_list,
        $.schema_map,
        $.choice_type,
        $.primitive_type,
        $.type_ref
      ),

    schema_table: ($) => seq("{", repeat(seq($.schema_rule, optional(","))), "}"),
    schema_union: ($) => prec.left(seq(choice($.schema_table, $.type_ref), repeat1(seq("|", choice($.schema_table, $.type_ref))))),
    schema_list: ($) => seq("[", $.schema_type, repeat($.limit), "]"),
    schema_map: ($) => seq("map", optional(seq("(", $.schema_type, repeat($.limit), ")")), "{", $.schema_type, repeat($.limit), "}"),

    choice_type: ($) => prec.left(seq($.scalar, repeat1(seq("|", $.scalar)))),

    primitive_type: (_) =>
      choice(
        "string", "bool", "int", "i8", "i16", "i32", "i64",
        "u8", "u16", "u32", "u64", "isize", "usize",
        "float", "f32", "f64", "duration", "size"
      ),

    type_ref: ($) => $.identifier,

    limit: ($) =>
      choice(
        seq(choice("min", "max"), choice($.duration, $.size, $.float, $.integer)),
        seq("format", $.identifier)
      ),

    member: ($) =>
      seq(
        field("key", $.dotted_key),
        choice(seq("=", field("value", $.value)), field("value", $.table)),
        optional(",")
      ),

    dotted_key: ($) => seq($.key_segment, repeat(seq(".", $.key_segment))),
    key_segment: ($) => choice($.identifier, $.quoted_string),

    value: ($) => choice($.table, $.list, $.block_string, $.scalar),

    table: ($) => seq("{", repeat($.member), "}"),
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
        $.bare_word
      ),

    boolean: (_) => choice("true", "false"),
    duration: (_) => token(/(?:0|[1-9](?:_?[0-9])*)(?:ns|us|ms|s|m|h|d)/),
    size: (_) => token(/(?:0|[1-9](?:_?[0-9])*)(?:KiB|MiB|GiB|TiB|KB|MB|GB|TB|B)/),
    float: (_) => token(/-?(?:0|[1-9](?:_?[0-9])*)(?:\.[0-9](?:_?[0-9])*(?:[eE][+-]?[0-9](?:_?[0-9])*)?|[eE][+-]?[0-9](?:_?[0-9])*)/),
    integer: (_) => token(choice(/-?0x[0-9a-fA-F](?:_?[0-9a-fA-F])*/, /-?0o[0-7](?:_?[0-7])*/, /-?0b[01](?:_?[01])*/, /-?(?:0|[1-9](?:_?[0-9])*)/)),

    quoted_string: (_) => token(seq('"', repeat(choice(/[^"\\\r\n]/, seq("\\", /./))), '"')),
    raw_string: (_) => token(seq("`", /[^`\r\n]*/, "`")),
    block_string: (_) => token(seq('"""', /[ \t]*\r?\n/, repeat(choice(/[^"]+/, /"[^"]/, /""[^"]/)), '"""')),

    identifier: (_) => /[A-Za-z_][A-Za-z0-9_]*/,
    bare_word: (_) => token(/(?:[A-Za-z_/]|\.(?![0-9]))[A-Za-z0-9_\-.:@+/]*/),
  },
});
