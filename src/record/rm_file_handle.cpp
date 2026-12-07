// Copyright (c) 2023-2027 Renmin University of China
// SPDX-License-Identifier: MulanPSL-2.0

#include "rm_file_handle.h"

/**
 * @description: 获取当前表中记录号为rid的记录
 * @param {Rid&} rid 记录号，指定记录的位置
 * @param {Context*} context
 * @return {unique_ptr<RmRecord>} rid对应的记录对象指针
 */
std::unique_ptr<RmRecord> RmFileHandle::get_record(const Rid& rid, Context* context) const {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 初始化一个指向RmRecord的指针（赋值其内部的data和size）
    int page_no = rid.page_no;
    int slot_no = rid.slot_no;
    if (slot_no < 0 || slot_no >= file_hdr_.num_records_per_page) {
        throw RecordNotFoundError(page_no, slot_no);
    }
    //利用之前实现的函数page_handle = fetch_page_handle(page_no)来获取指定记录所在的page handle
    auto page_handle = fetch_page_handle(page_no);
    const PageId page_id = page_handle.page->get_page_id();

    std::unique_ptr<RmRecord> record;
    try {
        //检查对应槽位是否有记录
        if (!Bitmap::is_set(page_handle.bitmap, slot_no)) {
            throw RecordNotFoundError(page_no, slot_no);
        }

        record = std::make_unique<RmRecord>(file_hdr_.record_size, page_handle.get_slot(slot_no));
    } catch (...) {
        buffer_pool_manager_->unpin_page(page_id, false);
        throw;
    }
    // 解除页面固定，不标记为脏页
    buffer_pool_manager_->unpin_page(page_id, false);
    return record;
}

/**
 * @description: 在当前表中插入一条记录，不指定插入位置
 * @param {const char*} buf 要插入的记录数据，只读取 record_size 字节
 * @param {Context*} context
 * @return {Rid} 插入的记录的记录号（位置）
 */
Rid RmFileHandle::insert_record(const char* buf, Context* context) {
    // Todo:
    // 1. 获取当前未满的page handle
    // 2. 在page handle中找到空闲slot位置
    // 3. 将buf复制到空闲slot位置
    // 4. 更新page_handle.page_hdr中的数据结构
    // 注意考虑插入一条记录后页面已满的情况，需要更新file_hdr_.first_free_page_no

    //buf是一个指针指向要插入的数据

    //1
    if (buf == nullptr) {
        throw InternalError("cannot insert record from null buffer");
    }
    //取得当前的空闲页
    auto page_handle = create_page_handle();
    const PageId page_id =page_handle.page->get_page_id();


    //2
    //找到空闲页中的第一个为0的槽
    const int slot_no = Bitmap::first_bit(false, page_handle.bitmap, file_hdr_.num_records_per_page);
    if (slot_no == file_hdr_.num_records_per_page) {
        buffer_pool_manager_->unpin_page(page_id, false);
        throw InternalError("record page has no free slot");
    }

    //3
    //将buf复制到空闲slot位置
    std::memcpy(page_handle.get_slot(slot_no), buf, file_hdr_.record_size);

    //4
    Bitmap::set(page_handle.bitmap, slot_no);
    page_handle.page_hdr->num_records++;

    //如果当前页已经满了，则更新file_hdr_.first_free_page_no为下一个空闲页
    if (page_handle.page_hdr->num_records == file_hdr_.num_records_per_page){
        file_hdr_.first_free_page_no = page_handle.page_hdr->next_free_page_no;
    }
    buffer_pool_manager_->unpin_page(page_id, true);
    return Rid{.page_no = page_id.page_no, .slot_no = slot_no};
}

/**
 * @description: 在当前表中的指定位置插入一条记录
 * @param {Rid&} rid 要插入记录的位置
 * @param {const char*} buf 要插入的记录数据，只读取 record_size 字节
 */
void RmFileHandle::insert_record(const Rid& rid, const char* buf) {
    // 后续恢复/回滚实验使用的扩展接口，不属于 Lab1 评分任务。
}

/**
 * @description: 删除记录文件中记录号为rid的记录
 * @param {Rid&} rid 要删除的记录的记录号（位置）
 * @param {Context*} context
 */
void RmFileHandle::delete_record(const Rid& rid, Context* context) {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 更新page_handle.page_hdr中的数据结构
    // 注意考虑删除一条记录后页面未满的情况，需要调用release_page_handle()
    const int page_no = rid.page_no;
    const int slot_no = rid.slot_no;

    // 1
    //  槽号越界时，在取页之前报错
    if (slot_no < 0 || slot_no >= file_hdr_.num_records_per_page) {
        throw RecordNotFoundError(page_no, slot_no);
    }
    auto page_handle = fetch_page_handle(page_no);
    const PageId page_id = page_handle.page->get_page_id();
    // 槽为空，说明这个位置没有可删除的记录
    if (!Bitmap::is_set(page_handle.bitmap, slot_no)) {
        buffer_pool_manager_->unpin_page(page_id, false);
        throw RecordNotFoundError(page_no, slot_no);
    }

    // 2
    //  保存删除之前的页面状态
    const bool was_full = page_handle.page_hdr->num_records == file_hdr_.num_records_per_page;

    // 把槽设为空闲，并减少当前页的记录数
    Bitmap::reset(page_handle.bitmap, slot_no);
    page_handle.page_hdr->num_records--;

    // 原来已满的页，现在重新有了空槽
    if (was_full) {
        release_page_handle(page_handle);
    }

    buffer_pool_manager_->unpin_page(page_id, true);
}

/**
 * @description: 更新记录文件中记录号为rid的记录
 * @param {Rid&} rid 要更新的记录的记录号（位置）
 * @param {const char*} buf 新记录的数据，只读取 record_size 字节
 * @param {Context*} context
 */
void RmFileHandle::update_record(const Rid& rid, const char* buf, Context* context) {
    // Todo:
    // 1. 获取指定记录所在的page handle
    // 2. 更新记录
    if (buf == nullptr) {
        throw InternalError("cannot update record from null buffer");
    }

    const int page_no = rid.page_no;
    const int slot_no = rid.slot_no;
    if (slot_no < 0 || slot_no >= file_hdr_.num_records_per_page) {
        throw RecordNotFoundError(page_no, slot_no);
    }
    //1
    auto page_handle = fetch_page_handle(page_no);
    const PageId page_id = page_handle.page->get_page_id();

    //2
    if (!Bitmap::is_set(page_handle.bitmap, slot_no)) {
        buffer_pool_manager_->unpin_page(page_id, false);
        throw RecordNotFoundError(page_no, slot_no);
    }
    std::memcpy(page_handle.get_slot(slot_no), buf, file_hdr_.record_size);
    // 标记页面为脏页
    buffer_pool_manager_->unpin_page(page_id, true);
}

/**
 * 以下函数为辅助函数，仅提供参考，可以选择完成如下函数，也可以删除如下函数，在单元测试中不涉及如下函数接口的直接调用
 */
/**
 * @description: 获取指定页面的页面句柄
 * @param {int} page_no 页面号
 * @return {RmPageHandle} 指定页面的句柄
 */
RmPageHandle RmFileHandle::fetch_page_handle(int page_no) const {
    // Todo:
    // 使用缓冲池获取指定页面，并生成page_handle返回给上层
    // if page_no is invalid, throw PageNotExistError exception
    // if(page_no < 0 || page_no >= file_hdr_.num_pages) {
    //     throw PageNotExistError(disk_manager_->get_file_name(fd_), page_no);
    // }
    //文件头也不需要获取
    if (page_no < RM_FIRST_RECORD_PAGE || page_no >= file_hdr_.num_pages) {
        throw PageNotExistError(disk_manager_->get_file_name(fd_), page_no);
    }
    // 输入当前文字描述符和pageno，从缓冲池中获取对应的page
    Page* page = buffer_pool_manager_->fetch_page(PageId{.fd = fd_, .page_no = page_no});
    return {&file_hdr_, page};
}

/**
 * @description: 创建一个新的page handle
 * @return {RmPageHandle} 新的PageHandle
 */
RmPageHandle RmFileHandle::create_new_page_handle() {
    // Todo:
    // 1.使用缓冲池来创建一个新page
    // 2.更新page handle中的相关信息
    // 3.更新file_hdr_
    
    //1
    //告诉缓冲池缓冲新页属于哪一个文件
    PageId page_id{.fd = fd_};
    Page* page =buffer_pool_manager_->new_page(&page_id);
    if(page == nullptr){
        throw InternalError("failed to create new page");
    }

    //2
    RmPageHandle page_handle{&file_hdr_, page};
    //当前页的存储记录数为0
    page_handle.page_hdr->num_records = 0;
    Bitmap::init(page_handle.bitmap, file_hdr_.bitmap_size);

    //3
    //更新文件头中的空闲页链表头为当前新创建的页号
    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;
    file_hdr_.first_free_page_no = page_id.page_no;
    // 更新文件的总页数，包含第0号文件头页
    file_hdr_.num_pages = page_id.page_no + 1;

    BufferPoolManager::mark_dirty(page);
    return page_handle;
}

/**
 * @brief 创建或获取一个空闲的page handle
 *
 * @return RmPageHandle 返回生成的空闲page handle
 * @note pin the page, remember to unpin it outside!
 */
RmPageHandle RmFileHandle::create_page_handle() {
    // Todo:
    // 1. 判断file_hdr_中是否还有空闲页
    //     1.1 没有空闲页：使用缓冲池来创建一个新page；可直接调用create_new_page_handle()
    //     1.2 有空闲页：直接获取第一个空闲页
    // 2. 生成page handle并返回给上层

    //本质是复用之前写好的两个函数
    // 空闲页链表为空，创建一张新的记录页
    if (file_hdr_.first_free_page_no == RM_NO_PAGE) {
        return create_new_page_handle();
    }

    // 取得空闲页链表中的第一页
    return fetch_page_handle(file_hdr_.first_free_page_no);
}

/**
 * @description: 当一个页面从没有空闲空间的状态变为有空闲空间状态时，更新文件头和页头中空闲页面相关的元数据
 */
void RmFileHandle::release_page_handle(RmPageHandle& page_handle) {
    // Todo:
    // 当page从已满变成未满，考虑如何更新：
    // 1. page_handle.page_hdr->next_free_page_no
    // 2. file_hdr_.first_free_page_no

    page_handle.page_hdr->next_free_page_no = file_hdr_.first_free_page_no;

    file_hdr_.first_free_page_no = page_handle.page->get_page_id().page_no;
}
