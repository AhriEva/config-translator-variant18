%{
#include "values.hpp"

int yylex();
void yyerror(const char* message);
#define POSITION(loc) Position{(loc).first_line, (loc).first_column}
%}

%locations
%error-verbose
%token NAME "имя" INTEGER "целое число" STRING "строка"
%token VAR "var" DICT "dict" PRINT "print" MOD "mod" EVAL "^{"

%%
document:
    declarations value { evaluation.root = $2; }
;

declarations:
    /* empty */
  | declarations VAR NAME '=' value ';'
    { evaluation.define($3, $5, POSITION(@3)); }
;

value:
    number
  | STRING
  | dictionary
  | EVAL expression '}' { $$ = $2; }
;

dictionary:
    DICT '(' ')' { $$ = evaluation.dictionary(); }
  | DICT '(' entries ')' { $$ = $3; }
;

entries:
    NAME '=' value
    { $$ = evaluation.field(evaluation.dictionary(), $1, $3, POSITION(@1)); }
  | entries ',' NAME '=' value
    { $$ = evaluation.field($1, $3, $5, POSITION(@3)); }
;

number:
    INTEGER { $$ = evaluation.number($1, '+', POSITION(@1)); }
  | sign INTEGER
    {
        if (@1.last_line != @2.first_line || @1.last_column != @2.first_column) {
            fail(POSITION(@1), "между знаком числа и цифрами не должно быть пробела");
        }
        $$ = evaluation.number($2, static_cast<char>($1), POSITION(@1));
    }
;

sign:
    '+' { $$ = '+'; }
  | '-' { $$ = '-'; }
;

expression:
    atom
  | expression '+' atom { $$ = evaluation.arithmetic($1, '+', $3, POSITION(@2)); }
  | expression '-' atom { $$ = evaluation.arithmetic($1, '-', $3, POSITION(@2)); }
;

atom:
    number
  | STRING
  | dictionary
  | NAME { $$ = evaluation.lookup($1, POSITION(@1)); }
  | '(' expression ')' { $$ = $2; }
  | PRINT '(' expression ')' { $$ = evaluation.print($3); }
  | MOD '(' expression ',' expression ')'
    { $$ = evaluation.arithmetic($3, '%', $5, POSITION(@1)); }
;
%%

void yyerror(const char* message) {
    fail(POSITION(yylloc), message);
}
