; Comments and directives
(schema_directive) @keyword.directive
(doc_comment) @comment.documentation
(comment) @comment

; Schema declarations and types
(use_statement "use" @keyword.import)
(schema_use "use" @keyword.import)

(type_alias
  "type" @keyword.type
  name: (identifier) @type.definition)

(primitive_type) @type.builtin
(type_ref) @type
(schema_map "map" @keyword)

(modifier
  name: ["min" "max" "format"] @keyword)
(modifier
  format: (format_name) @constant.builtin)

; Keys and fields
(schema_rule
  key: (key_segment) @property)
(schema_rule
  optional: "?" @operator)
(member
  key: (dotted_key) @property)

; Literals
(boolean) @boolean
(integer) @number
(float) @number.float
(duration) @number
(size) @number

(quoted_string) @string
(raw_string) @string
(block_string) @string
(bare_word) @string
(escape_sequence) @string.escape

; Punctuation and operators
["=" ":" "|"] @operator
["{" "}" "[" "]" "(" ")"] @punctuation.bracket
["," "."] @punctuation.delimiter
