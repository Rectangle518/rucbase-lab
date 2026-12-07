// Copyright (c) 2023-2027 Renmin University of China
// SPDX-License-Identifier: MulanPSL-2.0

#include "rm_scan.h"

#include "rm_file_handle.h"

/**
 * @brief 初始化file_handle和rid
 * @param file_handle
 */
RmScan::RmScan(const RmFileHandle* file_handle) : file_handle_(file_handle) {
    // Todo:
    // 初始化file_handle和rid（指向第一个存放了记录的位置）
    if(file_handle_ == nullptr) {
        throw InternalError("cannot scan a null record file");
    }
    rid_ = Rid{.page_no = RM_FIRST_RECORD_PAGE, .slot_no = -1};
    next();
}

/**
 * @brief 找到文件中下一个存放了记录的位置
 */
void RmScan::next() {
    // Todo:
    // 找到文件中下一个存放了记录的非空闲位置，用rid_来指向这个位置
    if(is_end()) {
        return;
    }
    const int slots_per_page = file_handle_->get_file_hdr().num_records_per_page;
    while(rid_.page_no<file_handle_->get_file_hdr().num_pages) {
        auto page_handle = file_handle_->fetch_page_handle(rid_.page_no);
        const PageId page_id = page_handle.page->get_page_id();
        const int next_slot = Bitmap::next_bit(true,page_handle.bitmap,slots_per_page,rid_.slot_no);

        file_handle_->buffer_pool_manager_->unpin_page(page_id,false);

        if(next_slot<slots_per_page) {
            rid_.slot_no = next_slot;
            return;
        }
        //当前页没有后续记录检查下一页
        rid_.page_no++;
        rid_.slot_no = -1;
    }
    rid_= Rid{.page_no = RM_NO_PAGE, .slot_no = -1};
}

/**
 * @brief ​ 判断是否到达文件末尾
 */
bool RmScan::is_end() const {
    // Todo: 修改返回值

    return rid_.page_no == RM_NO_PAGE;
}

/**
 * @brief RmScan内部存放的rid
 */
Rid RmScan::rid() const { return rid_; }