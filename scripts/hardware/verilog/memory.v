`timescale 1ns/1ps
`default_nettype none
// Только обычные циклы чтения и ранней записи, без регенерации и страничного режима.
module dram #(parameter N=8)(input [N-1:0] addr, input di,we_n,ras_n,cas_n, output dout);
    reg mem [0:(1<<(2*N))-1];
    reg [N-1:0] row;
    reg q;
    always @(negedge ras_n) row <= addr;
    always @(negedge cas_n) begin
        if (!ras_n && !we_n) mem[{row,addr}] <= di;
        if (!ras_n && we_n) q <= mem[{row,addr}];
    end
    assign #5 dout = !cas_n && we_n ? q : 1'bz;
endmodule

module dram64(input nc,di,we_n,ras_n,a0,a2,a1,vcc,a7,a5,a4,a3,a6,
              output dout, input cas_n,gnd);
    dram #(8) chip({a7,a6,a5,a4,a3,a2,a1,a0},di,we_n,ras_n,cas_n,dout);
endmodule

module dram256(input a8,di,we_n,ras_n,a0,a2,a1,vcc,a7,a5,a4,a3,a6,
               output dout, input cas_n,gnd);
    dram #(9) chip({a8,a7,a6,a5,a4,a3,a2,a1,a0},di,we_n,ras_n,cas_n,dout);
endmodule
