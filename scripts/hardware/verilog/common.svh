// Проверяем и неизвестные уровни. Успешный сценарий обязан вызвать done.
`define CHECK(expr) if ((expr) !== 1'b1) $fatal(1, "%s", `"expr`");
string trace;
initial begin
    if ($value$plusargs("trace=%s", trace)) begin
        $dumpfile(trace);
        $dumpvars(0, board);
    end
    #10000000 $fatal(1, "timeout");
end
task automatic done;
    $display("PASS");
    $finish;
endtask
