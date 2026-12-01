(doc_comment) @comment.documentation
(comment) @comment

(type_alias "type" @keyword.type name: (identifier) @type.definition)
(primitive_type) @type.builtin
(type_ref) @type
(schema_map "map" @keyword)
(limit ["min" "max"] @keyword)

(schema_rule key: (key_segment) @property)
(schema_rule optional: "?" @operator)
(member key: (dotted_key) @property)

(boolean) @boolean
(integer) @number
(float) @number.float
(duration) @number
(size) @number

(quoted_string) @string
(raw_string) @string
(block_string) @string
(bare_word) @string

["=" ":" "|"] @operator
["{" "}" "[" "]"] @punctuation.bracket
["," "."] @punctuation.delimiter
