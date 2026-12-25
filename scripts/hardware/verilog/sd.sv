`timescale 1ns/1ps
`default_nettype none
module test;
    reg mx=1, reset_n=1, u2_n=1, rd_n=1, wr_n=1, xtal=0, c3=0;
    reg [1:0] addr=0;
    reg [7:0] cpu=0;
    reg driving=0, present=1;
    wire [7:0] data;
    wire cs_n, clk, mosi, miso, cd_n;
    assign data = driving ? cpu : 8'bz;
    assign cd_n = present ? 1'b0 : 1'bz;
    board dut(mx, reset_n, u2_n, rd_n, wr_n, c3, xtal, addr, data, cs_n, clk, mosi, miso, cd_n);

`ifdef DUAL_AP6
    // При одинаковых данных конфликт двух источников не виден по значению ШД.
    always @(dut.u_DD4.oe_n or dut.u_DD5.oe_n)
        if (dut.u_DD4.oe_n === 1'b0 && dut.u_DD5.oe_n === 1'b0)
            $fatal(1,"DD4 and DD5 drive data simultaneously at %t",$time);
`endif

`ifdef MOTHERBOARD
    // Отличаем источник J1 от местного делителя по частоте.
    localparam FAST_NS = 400;
`else
    localparam FAST_NS = 500;
`endif
`ifdef C3_DIV8
    localparam SLOW_NS = 8*FAST_NS;
`else
    localparam SLOW_NS = 4000;
    always #125 xtal = ~xtal;
`endif
    always #(FAST_NS/2) c3 = ~c3;

    // Ответ карты начинается со старшего бита и меняется по спаду SPI.
    reg [7:0] response, received;
    integer rises=0, falls=0, packets=0, period_ns=SLOW_NS;
    reg active=0, selected=0;
    time last_edge;
    assign miso = (present && !cs_n && active && falls<8) ? response[7-falls] : 1'bz;

    always @(posedge clk) if (reset_n && $time > 100) begin
        if (!active || rises>=8 || rises!=falls) $fatal(1,"extra SCK at %t",$time);
        if (cs_n !== !selected) $fatal(1,"CS at %t",$time);
        if (rises && ($time-last_edge)!=period_ns)
            $fatal(1,"SCK period %0d, expected %0d",$time-last_edge,period_ns);
        last_edge=$time;
        received={received[6:0],mosi};
        rises=rises+1;
    end
    always @(negedge clk) if (active) falls=falls+1;

    task automatic idle_bus;
        if (data!==8'bz) $fatal(1,"bus not released: %h at %t",data,$time);
    endtask
    task automatic write_port(input [1:0] port, input [7:0] value);
        addr=port;
        #50; u2_n=0; wr_n=0;
        #50; cpu=value; driving=1;
        #300;
        if (data!==value) $fatal(1,"write conflict at FFF%0d: %h",4+port,data);
        wr_n=1; u2_n=1;
        #50; driving=0;
        #50; idle_bus();
    endtask
    task automatic read_port(input [1:0] port, output [7:0] value);
        addr=port;
        #50; u2_n=0; rd_n=0;
        #350; value=data; rd_n=1; u2_n=1;
        #100; idle_bus();
    endtask
`ifdef IR34
    localparam [3:0] UNUSED_STATUS = 4'bzzzz;
`else
    localparam [3:0] UNUSED_STATUS = 4'b0000;
`endif
    task automatic expect_port(input [1:0] port, input [7:0] expected);
        reg [7:0] value;
        read_port(port,value);
`ifdef IR34
        if (port==1) expected[5:2]=UNUSED_STATUS;
`endif
        if (value!==expected)
            $fatal(1,"FFF%0d: %h expected %h at %t",4+port,value,expected,$time);
    endtask
    task automatic control(input [3:0] mode);
        write_port(1,{4'b0,mode});
`ifdef IR34
        if (dut.control_out!==mode) $fatal(1,"CTRL %b expected %b",dut.control_out,mode);
`endif
        selected=mode[0];
        period_ns=mode[1] ? FAST_NS : SLOW_NS;
        if (cs_n!==!selected || clk!==0) $fatal(1,"control %h",mode);
        expect_port(1,{!present,3'b100,mode});
    endtask

    // У маппера /U2 — дешифрация адреса. Проверяем окно до начала /WR.
    task automatic address_probe;
        integer port;
        for (port=0;port<4;port=port+1) begin
            addr=port;
            #50; u2_n=0;
            #100; idle_bus();
            u2_n=1;
            #100; idle_bus();
        end
        addr=1;
    endtask

`ifdef IR34
    // QA тактирует автомат и между байтами. QB в это время удерживает SCK в нуле.
    task automatic idle_clock(input time period);
        time first_edge;
        @(posedge dut.u_DD11.y);
        first_edge=$time;
        @(posedge dut.u_DD11.y);
        if ($time-first_edge!=period || dut.u_DD11.z!==0 || clk!==0)
            $fatal(1,"idle clock F=%0d expected %0d, SCK=%b",$time-first_edge,period,clk);
    endtask
`endif

    task automatic prepare(input [7:0] reply);
        if (clk!==0) $fatal(1,"SCK not idle at %t",$time);
        response=reply;
        received=0; rises=0; falls=0; active=1;
    endtask
    integer tx_errors=0;
    reg sweep=0;
    task automatic completed(input [7:0] sent);
        if (sweep && received!==sent) begin
            if (tx_errors==0) $display("MOSI: %h -> %h",sent,received);
            tx_errors=tx_errors+1;
        end
        if (rises!=8 || falls!=8 || clk!==0 || (!sweep && received!==sent))
            $fatal(1,"byte %0d: edges %0d/%0d, MOSI %h expected %h at %t",
                   packets,rises,falls,received,sent,$time);
        active=0; packets=packets+1;
    endtask
    task automatic exchange(input [7:0] tx, input [7:0] rx);
        reg [7:0] status;
        integer polls;
        prepare(rx);
        write_port(0,tx);
        // Пауза до первой пробы соответствует интервалу порядка 13 тактов ВМ80.
        #6000;
        for (polls=0;polls<32;polls=polls+1) begin
            read_port(1,status);
            if (status[7]!==0 || status[5:0]!=={UNUSED_STATUS,period_ns!=SLOW_NS,selected})
                $fatal(1,"status %h at %t",status,$time);
            if (status[6]===1) polls=32;
            else #1000;
        end
        if (status[6]!==1) $fatal(1,"READY timeout, SCK=%0d",rises);
        completed(tx);
        expect_port(0,rx);
    endtask

    integer i;
    reg [7:0] old_byte;
    string trace;
    initial begin
        if ($value$plusargs("trace=%s",trace)) begin
            $dumpfile(trace);
            $dumpvars(0,test);
        end
        #30; reset_n=0; #500; reset_n=1; #1200;
        if ($test$plusargs("sweep")) begin
            control(3);
            sweep=1;
            for (i=0;i<256;i=i+1) exchange(i,8'hff);
            if (tx_errors) $fatal(1,"MOSI errors %0d/256",tx_errors);
            $display("PASS MOSI errors 0/256");
            $finish;
        end
        idle_bus();
        expect_port(1,8'h40);
        address_probe();
        // Чужой порт со стробами шины, но без выборки /U2.
        rd_n=0; #200; idle_bus(); rd_n=1;
        cpu=8'hff; driving=1; wr_n=0; #200; wr_n=1; #50; driving=0;
        expect_port(1,8'h40);
        present=0;
        expect_port(1,8'hc0);
        present=1;
        // В STD те же порты доступны через /U2. Переключение MX сохраняет CTRL.
        mx=0;
        address_probe();
        expect_port(1,8'h40);
        control(3);
        mx=1;
        expect_port(1,8'h43);
        control(0);
        for (i=0;i<16;i=i+1) begin
            control(i & 14);
            control(i | 1);
            control(i & 14);
        end
        control(0);
`ifdef IR34
        idle_clock(SLOW_NS);
        control(2);
        idle_clock(FAST_NS);
        control(0);
        idle_clock(SLOW_NS);
`endif
        // Во время стартовых 80 тактов карта отключена, обе линии данных подтянуты.
        repeat (10) exchange(8'hff,8'hff);
        control(1);
        exchange(8'h40,8'hff);
        exchange(8'h95,8'h01);
        // Сброс посередине передачи, когда уже были реальные импульсы.
        prepare(8'haa);
        write_port(0,8'h55);
        wait (falls==2);
        #100; reset_n=0;
        #500;
        active=0;
        if (clk!==0 || cs_n!==1 || mosi!==1) $fatal(1,"reset during SPI");
        reset_n=1; #1200;
        expect_port(1,8'h40);
        control(0);
        control(2);
        control(3);
        // Сдвигаем фазу записи относительно такта, перебираем все значения TX и RX.
        for (i=0;i<256;i=i+1) begin
            #37;
            exchange(i, (i*73+19) & 255);
        end
`ifdef PVV
        expect_port(2,8'hca);
        expect_port(3,8'h43);
        prepare(8'h36);
        write_port(2,8'h96);
        #6500;
        completed(8'h96);
        expect_port(0,8'h36);
        write_port(3,8'h0a);
        expect_port(1,8'h4a);
        control(3);
        // Чтение DATA через 13 T после записи каждого байта без опроса READY.
        for (i=0;i<512;i=i+1) begin
            prepare(i*13+7);
            write_port(0,8'hff);
            #6000;
            completed(8'hff);
            expect_port(0,i*13+7);
            #2500;
        end
`else
        // DATA запускает первый байт. NEXT читает предыдущий и отправляет FF.
        old_byte=8'had;
        prepare(old_byte);
        write_port(0,8'hff);
        for (i=1;i<512;i=i+1) begin
            #(19*FAST_NS-500);
            completed(8'hff);
            prepare(i*13+7);
            expect_port(2,old_byte);
            old_byte=i*13+7;
        end
        #(19*FAST_NS-500);
        completed(8'hff);
        expect_port(0,old_byte);
        expect_port(1,8'h43);
        expect_port(3,8'bz);
        write_port(3,0);
        selected=0;
        expect_port(1,8'h40);
`endif
        #5000;
        $display("PASS bytes=%0d fast_period_ns=%0d",packets,FAST_NS);
        $finish;
    end
    initial #20000000 $fatal(1,"timeout");
endmodule
