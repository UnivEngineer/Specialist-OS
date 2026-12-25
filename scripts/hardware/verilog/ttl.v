`timescale 1ns/1ps
`default_nettype none
// Порты перечислены в порядке ножек DIP. Условные задержки разделяют события.
// Задержки не моделируют разброс конкретных серий микросхем.

module ls08(input a,b, output y, input c,d, output z, input gnd,
            output w, input e,f, output v, input g,h,vcc);
    and #2 (y,a,b), (z,c,d), (w,e,f), (v,g,h);
endmodule

module ls00(input a,b, output y, input c,d, output z, input gnd,
            output w, input e,f, output v, input g,h,vcc);
    nand #2 (y,a,b), (z,c,d), (w,e,f), (v,g,h);
endmodule

module ls32(input a,b, output y, input c,d, output z, input gnd,
            output w, input e,f, output v, input g,h,vcc);
    or #2 (y,a,b), (z,c,d), (w,e,f), (v,g,h);
endmodule

module ls86(input a,b, output y, input c,d, output z, input gnd,
            output w, input e,f, output v, input g,h,vcc);
    xor #2 (y,a,b), (z,c,d), (w,e,f), (v,g,h);
endmodule

module ls04(input a, output y, input b, output z, input c, output w, input gnd,
            output u, input d, output v, input e, output t, input f,vcc);
    not #2 (y,a), (z,b), (w,c), (u,d), (v,e), (t,f);
endmodule

module ls138(input a,b,c,en1_n,en2_n,en3, output y7, input gnd,
             output y6,y5,y4,y3,y2,y1,y0, input vcc);
    assign #3 {y7,y6,y5,y4,y3,y2,y1,y0} =
        (en3 & ~en1_n & ~en2_n) ? ~(8'b1 << {c,b,a}) : 8'hff;
endmodule

module ls175(input clr_n, output q0,n0, input d0,d1, output n1,q1, input gnd,clk,
             output q2,n2, input d2,d3, output n3,q3, input vcc);
    reg [3:0] q;
    always @(posedge clk or negedge clr_n)
        q <= clr_n ? {d3,d2,d1,d0} : 4'd0;
    assign #4 {q3,q2,q1,q0} = q;
    assign #4 {n3,n2,n1,n0} = ~q;
endmodule

module dff(input clr_n,d,clk,set_n, output q,nq);
    reg state;
    always @(posedge clk or negedge clr_n or negedge set_n)
        if (!clr_n) state <= 0;
        else if (!set_n) state <= 1;
        else state <= d;
    assign #4 q = state;
    assign #4 nq = ~state;
endmodule

module ls74(input c1,d1,k1,s1, output q1,n1, input gnd,
            output n2,q2, input s2,k2,d2,c2,vcc);
    dff first(c1,d1,k1,s1,q1,n1), second(c2,d2,k2,s2,q2,n2);
endmodule

module count4(input clk,clr, output [3:0] q);
    reg [3:0] value;
    always @(negedge clk or posedge clr)
        value <= clr ? 4'd0 : value + 1'b1;
    assign #5 q = value;
endmodule

module ls393(input k1,c1, output a0,a1,a2,a3, input gnd,
             output b3,b2,b1,b0, input c2,k2,vcc);
    count4 first(k1,c1,{a3,a2,a1,a0}), second(k2,c2,{b3,b2,b1,b0});
endmodule

module ls165(input load_n,clk,d4,d5,d6,d7, output nq, input gnd,
             output q, input serial,d0,d1,d2,d3,inhibit,vcc);
    reg [7:0] value;
    wire [7:0] parallel = {d7,d6,d5,d4,d3,d2,d1,d0};
    wire gated = clk | inhibit;
    // Параллельная загрузка прозрачна при низком /PL.
    always @(parallel or negedge load_n)
        if (!load_n) value <= parallel;
    always @(posedge gated)
        if (load_n) value <= {value[6:0],serial};
    assign #4 q = value[7];
    assign #4 nq = ~value[7];
endmodule

module ls164(input a,b, output q0,q1,q2,q3, input gnd,clk,clr_n,
             output q4,q5,q6,q7, input vcc);
    reg [7:0] value;
    always @(posedge clk or negedge clr_n)
        value <= clr_n ? {value[6:0],a & b} : 8'b0;
    assign #4 {q7,q6,q5,q4,q3,q2,q1,q0} = value;
endmodule

module hct595(output q1,q2,q3,q4,q5,q6,q7, input gnd, output serial_out,
              input clr_n,shift,latch,oe_n,serial, output q0, input vcc);
    reg [7:0] value, saved;
    always @(posedge shift or negedge clr_n)
        value <= clr_n ? {value[6:0],serial} : 8'b0;
    always @(posedge latch) saved <= value;
    assign #4 serial_out = value[7];
    assign #3 {q7,q6,q5,q4,q3,q2,q1,q0} = oe_n ? 8'bz : saved;
endmodule

module ls245(input dir, inout a0,a1,a2,a3,a4,a5,a6,a7, input gnd,
             inout b7,b6,b5,b4,b3,b2,b1,b0, input oe_n,vcc);
    assign #3 {b7,b6,b5,b4,b3,b2,b1,b0} = !oe_n && dir ? {a7,a6,a5,a4,a3,a2,a1,a0} : 8'bz;
    assign #3 {a7,a6,a5,a4,a3,a2,a1,a0} = !oe_n && !dir ? {b7,b6,b5,b4,b3,b2,b1,b0} : 8'bz;
endmodule

module ls257(input sel,a0,b0, output q0, input a1,b1, output q1, input gnd,
             output q2, input b2,a2, output q3, input b3,a3,oe_n,vcc);
    assign #3 {q3,q2,q1,q0} = oe_n ? 4'bz : (sel ? {b3,b2,b1,b0} : {a3,a2,a1,a0});
endmodule

module ahc125(input e0,a0, output q0, input e1,a1, output q1, input gnd,
              output q2, input a2,e2, output q3, input a3,e3,vcc);
    bufif0 #2 (q0,a0,e0), (q1,a1,e1), (q2,a2,e2), (q3,a3,e3);
endmodule

module ls02(output y, input a,b, output z, input c,d,gnd,
            input e,f, output w, input g,h, output v, input vcc);
    nor #2 (y,a,b), (z,c,d), (w,e,f), (v,g,h);
endmodule

module ls06(input a, output y, input b, output z, input c, output w, input gnd,
            output u, input d, output v, input e, output t, input f,vcc);
    bufif1 #2 (y,1'b0,a), (z,1'b0,b), (w,1'b0,c),
              (u,1'b0,d), (v,1'b0,e), (t,1'b0,f);
endmodule

module ls10(input a,b,d,e,f, output z, input gnd, output w,
            input g,h,i, output y, input c,vcc);
    nand #2 (y,a,b,c), (z,d,e,f), (w,g,h,i);
endmodule

module ls21(input a,b,nc3,c,d, output y, input gnd, output z,
            input e,f,nc11,g,h,vcc);
    and #2 (y,a,b,c,d), (z,e,f,g,h);
endmodule

module ls30(input a,b,c,d,e,f,gnd, output y, input nc9,nc10,g,h,nc13,vcc);
    nand #2 (y,a,b,c,d,e,f,g,h);
endmodule

module ls139(input en0,a,b, output y0,y1,y2,y3, input gnd,
             output z3,z2,z1,z0, input d,c,en1,vcc);
    assign #3 {y3,y2,y1,y0} = en0 ? 4'hf : ~(4'b1 << {b,a});
    assign #3 {z3,z2,z1,z0} = en1 ? 4'hf : ~(4'b1 << {d,c});
endmodule

module ls155(input c,g,b, output y3,y2,y1,y0, input gnd,
             output z0,z1,z2,z3, input a,h,k,vcc);
    assign #3 {y3,y2,y1,y0} = (g | !c) ? 4'hf : ~(4'b1 << {b,a});
    assign #3 {z3,z2,z1,z0} = (h | k)  ? 4'hf : ~(4'b1 << {b,a});
endmodule

module ls156(input c,g,b, output y3,y2,y1,y0, input gnd,
             output z0,z1,z2,z3, input a,h,k,vcc);
    wire [7:0] n;
    ls155 dec(c,g,b,n[3],n[2],n[1],n[0],gnd,n[4],n[5],n[6],n[7],a,h,k,vcc);
    bufif0 (y0,1'b0,n[0]), (y1,1'b0,n[1]), (y2,1'b0,n[2]), (y3,1'b0,n[3]),
           (z0,1'b0,n[4]), (z1,1'b0,n[5]), (z2,1'b0,n[6]), (z3,1'b0,n[7]);
endmodule

module ls153(input g,b,d3,d2,d1,d0, output y, input gnd, output z,
             input e0,e1,e2,e3,a,h,vcc);
    wire [3:0] d = {d3,d2,d1,d0};
    wire [3:0] e = {e3,e2,e1,e0};
    assign #3 y = g ? 0 : d[{b,a}];
    assign #3 z = h ? 0 : e[{b,a}];
endmodule

module ls174(input clr_n, output q0, input d0,d1, output q1, input d2,
             output q2, input gnd,clk, output q3, input d3, output q4,
             input d4,d5, output q5, input vcc);
    reg [5:0] q;
    always @(posedge clk or negedge clr_n)
        q <= clr_n ? {d5,d4,d3,d2,d1,d0} : 6'd0;
    assign #3 {q5,q4,q3,q2,q1,q0} = q;
endmodule

// КР1533ИР34. Две независимые прозрачные защёлки с асинхронным сбросом.
module als873(input ra_n,oea_n,a0,a1,a2,a3,b0,b1,b2,b3,oeb_n,gnd,rb_n,leb,
              output qb3,qb2,qb1,qb0,qa3,qa2,qa1,qa0, input lea,vcc);
    reg [3:0] qa,qb;
    always @* if (!ra_n) qa <= 0; else if (lea) qa <= {a3,a2,a1,a0};
    always @* if (!rb_n) qb <= 0; else if (leb) qb <= {b3,b2,b1,b0};
    assign #4 {qa3,qa2,qa1,qa0} = oea_n ? 4'bz : qa;
    assign #4 {qb3,qb2,qb1,qb0} = oeb_n ? 4'bz : qb;
endmodule

// КР1533ИР38. Каждая четвёрка принимает данные по фронту своего такта.
module als874(input ra_n,oea_n,a0,a1,a2,a3,b0,b1,b2,b3,oeb_n,gnd,rb_n,clkb,
              output qb3,qb2,qb1,qb0,qa3,qa2,qa1,qa0, input clka,vcc);
    reg [3:0] qa,qb;
    always @(posedge clka or negedge ra_n)
        qa <= ra_n ? {a3,a2,a1,a0} : 4'd0;
    always @(posedge clkb or negedge rb_n)
        qb <= rb_n ? {b3,b2,b1,b0} : 4'd0;
    assign #6 {qa3,qa2,qa1,qa0} = oea_n ? 4'bz : qa;
    assign #6 {qb3,qb2,qb1,qb0} = oeb_n ? 4'bz : qb;
endmodule

module ls373(input oe_n, output q0, input d0,d1, output q1,q2, input d2,d3,
             output q3, input gnd,le, output q4, input d4,d5, output q5,q6,
             input d6,d7, output q7, input vcc);
    reg [7:0] q;
    always @* if (le) q <= {d7,d6,d5,d4,d3,d2,d1,d0};
    assign #3 {q7,q6,q5,q4,q3,q2,q1,q0} = oe_n ? 8'bz : q;
endmodule

module ls374(input oe_n, output q0, input d0,d1, output q1,q2, input d2,d3,
             output q3, input gnd,clk, output q4, input d4,d5, output q5,q6,
             input d6,d7, output q7, input vcc);
    reg [7:0] q;
    always @(posedge clk) q <= {d7,d6,d5,d4,d3,d2,d1,d0};
    assign #3 {q7,q6,q5,q4,q3,q2,q1,q0} = oe_n ? 8'bz : q;
endmodule

module i8282(input d0,d1,d2,d3,d4,d5,d6,d7,oe_n,gnd,le,
             output q7,q6,q5,q4,q3,q2,q1,q0, input vcc);
    ls373 latch(oe_n,q0,d0,d1,q1,q2,d2,d3,q3,gnd,le,q4,d4,d5,q5,q6,d6,d7,q7,vcc);
endmodule

module i8286(inout a0,a1,a2,a3,a4,a5,a6,a7, input oe_n,gnd,tx,
             inout b7,b6,b5,b4,b3,b2,b1,b0, input vcc);
    ls245 bus(tx,a0,a1,a2,a3,a4,a5,a6,a7,gnd,b7,b6,b5,b4,b3,b2,b1,b0,oe_n,vcc);
endmodule

module ap16(input cs_n, output w0, inout d0, input r0, output w1, inout d1,
            input r1,gnd,r2, inout d2, output w2, input r3, inout d3,
            output w3, input dce,vcc);
    assign #3 {w3,w2,w1,w0} = !cs_n && dce  ? {d3,d2,d1,d0} : 4'bz;
    assign #3 {d3,d2,d1,d0} = !cs_n && !dce ? {r3,r2,r1,r0} : 4'bz;
endmodule
