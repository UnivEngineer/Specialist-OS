reg display_mode, ras_n, we_n, a14_n, a15_n, a16, a17, c12, c13;
reg [2:0] cas_n;
assign {XP18[18],XP18[14],XP18[15],XP18[12],XP18[13],XP18[17],XP18[16]} =
       {display_mode,a14_n,a15_n,a16,a17,c12,c13};
assign {XP18[4],XP18[3],XP18[5],XP1[4],XP1[3]} = {cas_n,ras_n,we_n};
`ifdef REV0
tran(J1[2],J1[1]), (J2[2],J2[1]), (J3[2],J3[1]), (J4[2],J4[1]), (J5[2],J5[1]);
`endif
wire ra7 = display_mode ? (ras_n ? c12 : 0) : (ras_n ? a15_n : a14_n);
wire ra8 = display_mode ? (ras_n ? c13 : 0) : (ras_n ? a17 : a16);
// Имитируем выдачу байта из цветовой памяти и фронт /WRB на DD3.
reg [7:0] color;
reg [1:0] sync_in;
assign {XP17[1],XP17[2]} = sync_in;
assign {XP17[10],XP18[9]} = 2'b00;
assign {XS4[24],XS4[23],XS4[22],XS4[21],XS4[6],XS4[5],XS4[4],XS4[3]} = color;
wire [7:0] latched = {DD4[18],DD4[17],DD4[14],DD4[13],DD4[8],DD4[7],DD4[4],DD4[3]};
integer i, floating=0;
initial begin
    for (i=0; i<256; i=i+1) begin
        {display_mode,ras_n,a14_n,a15_n,a16,a17,c12,c13} = i[7:0];
        we_n = ^i[7:0]; cas_n = ~(3'b1 << i[1:0]); #20;
        `CHECK({XS3[14],XS2[14],XS1[14]} == cas_n)
        `CHECK({XS3[16],XS2[16],XS1[16],XS4[16]} == {4{ras_n}})
        `CHECK({XS3[15],XS2[15],XS1[15]} == {3{we_n}})
        `CHECK({XS3[9],XS2[9],XS1[9],XS4[9]} == {{3{ra8}},1'b0})
        `CHECK({XS3[20],XS2[20]} == {2{ra7}})
`ifdef REV0
        `CHECK({J1[3],J5[3]} == {ras_n,we_n})
`endif
    end
    for (i=0; i<256; i=i+1) begin
        sync_in=i[1:0]; color=i; ras_n=0; #20;
        ras_n=1; #20; color=~color; #20;
        if (latched === 8'bz) floating = floating+1;
        else `CHECK(latched == i[7:0])
`ifndef REV0
        `CHECK(R1[1] == &sync_in)
`endif
    end
    $display("HW-020 DD3 /OE=%b, DD4 inputs Z: %0d/256",DD3[1],floating);
`ifdef REV0
    `CHECK(floating == 256 && DD3[1] == 1)
`else
    if (floating) $fatal(1,"DD3 disabled %0d/256",floating);
    if ($test$plusargs("issues")) $display("HW-014 R1.1 = HSync AND VSync: 4/4");
`endif
    done();
end
